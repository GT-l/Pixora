#include "PhotoLibrary.h"
#include "PhotoRepository.h"
#include "XmpMetadata.h"

#include <utility>
#include <algorithm>
#include <QScopedValueRollback>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QtConcurrent/QtConcurrentRun>

namespace pixora {

PhotoLibrary::PhotoLibrary(QObject *parent) : QAbstractListModel(parent)
{
    // 同一张照片的连续评级和颜色写入必须按用户操作顺序落盘。
    m_writes.setMaxThreadCount(1);
}

int PhotoLibrary::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_photos.size();
}

QVariant PhotoLibrary::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_photos.size())
        return QVariant();
    const PhotoRecord &p = m_photos.at(index.row());
    switch (role) {
    case IdRole:          return p.id;
    case PathRole:        return p.path;
    case FileNameRole:    return p.fileName;
    case FormatRole:      return p.format;
    case FileSizeRole:    return p.fileSize;
    case WidthRole:       return p.width;
    case HeightRole:      return p.height;
    case ModifiedRole:    return p.modified.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    case CapturedRole:    return p.captured.isValid() ? p.captured.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QString();
    case RatingRole:      return p.rating;
    case ColorRole:       return static_cast<int>(p.colorLabel);
    case ReviewStateRole: return static_cast<int>(p.reviewState);
    case SelectedRole:          return m_selected.contains(index.row());
    case CompanionPathRole:     return p.companionPath;
    case CompanionFormatRole:   return p.companionFormat;
    default:                    return QVariant();
    }
}

bool PhotoLibrary::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid()) return false;
    if (role == SelectedRole) {
        if (value.toBool()) m_selected.insert(index.row());
        else m_selected.remove(index.row());
        emit dataChanged(index, index, { SelectedRole });
        emit selectionChanged();
        return true;
    }
    return QAbstractListModel::setData(index, value, role);
}

QHash<int, QByteArray> PhotoLibrary::roleNames() const
{
    return {
        { IdRole, "photoId" }, { PathRole, "path" }, { FileNameRole, "fileName" },
        { FormatRole, "format" }, { FileSizeRole, "fileSize" }, { WidthRole, "width" },
        { HeightRole, "height" }, { ModifiedRole, "modified" }, { CapturedRole, "captured" },
        { RatingRole, "rating" }, { ColorRole, "colorLabel" },
        { ReviewStateRole, "reviewState" }, { SelectedRole, "selected" },
        { CompanionPathRole, "companionPath" }, { CompanionFormatRole, "companionFormat" }
    };
}

void PhotoLibrary::setPhotos(const QVector<PhotoRecord> &photos)
{
    beginResetModel();
    finishWrites();
    m_failedFields.clear();
    m_photos = photos;
    rebuildRows();
    m_selected.clear();
    m_lastSelectedRow = -1;
    endResetModel();
    emit photosChanged();
    emit selectionChanged();
}

QVariantMap PhotoLibrary::photoAt(int row) const
{
    QVariantMap map;
    if (row < 0 || row >= m_photos.size()) return map;
    map = m_photos.at(row).toJson().toVariantMap();
    map.insert(QStringLiteral("row"), row);
    return map;
}

void PhotoLibrary::rebuildRows()
{
    m_rows.clear();
    m_rows.reserve(m_photos.size());
    // 与原线性查找保持一致，重复 ID 返回第一行。
    for (int row = m_photos.size() - 1; row >= 0; --row)
        m_rows.insert(m_photos.at(row).id, row);
}

int PhotoLibrary::rowForId(const QString &id) const
{
    return m_rows.value(id, -1);
}

QStringList PhotoLibrary::selectedIds() const
{
    QStringList ids;
    for (const int row : m_selected) {
        if (row >= 0 && row < m_photos.size()) ids << m_photos.at(row).id;
    }
    return ids;
}

QVector<int> PhotoLibrary::selectedRows() const
{
    QVector<int> rows;
    for (const int row : m_selected) rows.push_back(row);
    return rows;
}

bool PhotoLibrary::isSelected(int row) const
{
    return m_selected.contains(row);
}

void PhotoLibrary::replaceSelection(const QSet<int> &rows)
{
    if (rows == m_selected) return;
    m_selected = rows;
    if (!m_photos.isEmpty())
        emit dataChanged(index(0), index(m_photos.size() - 1), { SelectedRole });
    emit selectionChanged();
}

void PhotoLibrary::selectAll()
{
    QSet<int> rows;
    for (int i = 0; i < m_photos.size(); ++i) rows.insert(i);
    replaceSelection(rows);
}

void PhotoLibrary::clearSelection()
{
    replaceSelection({});
}

void PhotoLibrary::toggleSelection(int row)
{
    if (row < 0 || row >= m_photos.size()) return;
    if (m_selected.contains(row)) m_selected.remove(row);
    else m_selected.insert(row);
    m_lastSelectedRow = row;
    emit dataChanged(index(row), index(row), { SelectedRole });
    emit selectionChanged();
}

void PhotoLibrary::selectRange(int fromRow, int toRow)
{
    if (m_photos.isEmpty()) return;
    const int lo = qBound(0, qMin(fromRow, toRow), m_photos.size() - 1);
    const int hi = qBound(0, qMax(fromRow, toRow), m_photos.size() - 1);
    for (int i = lo; i <= hi; ++i) m_selected.insert(i);
    m_lastSelectedRow = toRow;
    if (!m_photos.isEmpty())
        emit dataChanged(index(lo), index(hi), { SelectedRole });
    emit selectionChanged();
}

void PhotoLibrary::applyRating(int row, int rating)
{
    if (row < 0 || row >= m_photos.size()) return;
    const PhotoRecord photo = m_photos.at(row);
    // 界面先行：模型立即更新（星级 UI 不等磁盘），XMP 写移出 GUI 线程（D1）。
    // 模型星级始终是用户刚点的那颗星；写盘目标由协同处理选项决定：
    // 一起 = 主文件 + 伴生 RAW；仅 JPG = 只写主文件；仅 RAW = 只写伴生 sidecar。
    const int value = qBound(0, rating, 5);
    m_photos[row].rating = value;
    if (!m_batchMarking) emit dataChanged(index(row), index(row), { RatingRole });
    const int pairTarget = m_pairTarget;
    const QString companion = photo.companionPath;
    persistFieldAsync(photo.id, RatingRole, [value, pairTarget, companion](PhotoRepository &repo,
                                                              const QString &photoId) {
        if (pairTarget != 2) {
            const Error e = repo.setRating(photoId, value);
            if (e) return e;
        }
        if (!companion.isEmpty() && pairTarget != 1)
            return repo.setRatingForPath(companion, value);
        return Error::ok();
    });
}

void PhotoLibrary::applyColor(int row, int color)
{
    if (row < 0 || row >= m_photos.size()) return;
    const QString id = m_photos.at(row).id;
    const ColorLabel label = static_cast<ColorLabel>(qBound(0, color, 6));
    m_photos[row].colorLabel = label;
    if (!m_batchMarking) emit dataChanged(index(row), index(row), { ColorRole });
    persistFieldAsync(id, ColorRole, [label](PhotoRepository &repo, const QString &photoId) {
        return repo.setColorLabel(photoId, label);
    });
}

void PhotoLibrary::persistFieldAsync(const QString &photoId, int role,
                                     const std::function<Error(PhotoRepository &, const QString &)> &write)
{
    ++m_editRevision;
    // 串行写入 XMP，完成后在界面线程报告错误。
    auto *watcher = new QFutureWatcher<Error>(this);
    connect(watcher, &QFutureWatcherBase::finished, this,
            [this, watcher, photoId]() {
                const Error err = watcher->result();
                if (err)
                    emit errorOccurred(QStringLiteral("照片信息保存失败（%1）：%2")
                                           .arg(photoId, err.message()));
                watcher->deleteLater();
            });
    watcher->setFuture(QtConcurrent::run(&m_writes, [this, write, photoId, role]() -> Error {
        PhotoRepository repo;
        const auto error = write(repo, photoId);
        const auto field = qMakePair(photoId, role);
        if (error && role != WidthRole) m_failedFields.insert(field);
        else m_failedFields.remove(field);
        return error;
    }));
}

bool PhotoLibrary::markSelection(int role, int value)
{
    const auto rows = selectedRows();
    if (rows.isEmpty()) return false;
    // 快照固定本轮范围，避免每处理一张都让筛选器重建可见选区。
    {
        QScopedValueRollback<bool> batch(m_batchMarking, true);
        for (const int row : rows) {
            if (role == RatingRole) applyRating(row, value);
            else applyColor(row, value);
        }
    }
    const auto bounds = std::minmax_element(rows.cbegin(), rows.cend());
    emit dataChanged(index(*bounds.first), index(*bounds.second), { role });
    return true;
}

bool PhotoLibrary::setRatingForSelection(int rating)
{
    return markSelection(RatingRole, rating);
}

bool PhotoLibrary::setColorForSelection(int color)
{
    return markSelection(ColorRole, color);
}

bool PhotoLibrary::setRatingForRow(int row, int rating)
{
    if (row < 0 || row >= m_photos.size()) return false;
    applyRating(row, rating);
    return true;
}

bool PhotoLibrary::setColorForRow(int row, int color)
{
    if (row < 0 || row >= m_photos.size()) return false;
    applyColor(row, color);
    return true;
}

void PhotoLibrary::selectIds(const QStringList &ids)
{
    const QSet<QString> wanted(ids.begin(), ids.end());
    QSet<int> rows;
    for (int i = 0; i < m_photos.size(); ++i)
        if (wanted.contains(m_photos.at(i).id)) rows.insert(i);
    replaceSelection(rows);
}

void PhotoLibrary::selectByReviewState(int state)
{
    m_selected.clear();
    const ReviewState s = static_cast<ReviewState>(state);
    for (int i = 0; i < m_photos.size(); ++i) {
        if (m_photos.at(i).reviewState == s) m_selected.insert(i);
    }
    if (!m_photos.isEmpty())
        emit dataChanged(index(0), index(m_photos.size() - 1), { SelectedRole });
    emit selectionChanged();
}

void PhotoLibrary::applyReviewState(const QString &photoId, int state)
{
    const int row = rowForId(photoId);
    if (row < 0) return;
    const auto value = static_cast<ReviewState>(qBound(0, state, 2));
    if (m_photos[row].reviewState == value) return;
    ++m_editRevision;
    m_photos[row].reviewState = value;
    // 网格/列表/预览按 ReviewStateRole 绑定，dataChanged 后即时刷新
    emit dataChanged(index(row), index(row), { ReviewStateRole });
}

void PhotoLibrary::applyPixelSize(const QString &photoId, int width, int height)
{
    if (width <= 0 || height <= 0) return;
    const int row = rowForId(photoId);
    if (row < 0) return;
    if (m_photos[row].width == width && m_photos[row].height == height) return;
    m_photos[row].width = width;
    m_photos[row].height = height;
    // 预览面板「详细信息」绑 WidthRole/HeightRole，dataChanged 后必须即时重算
    emit dataChanged(index(row), index(row), { WidthRole, HeightRole });
    persistFieldAsync(photoId, WidthRole, [width, height](PhotoRepository &repo, const QString &id) {
        return repo.setPixelSize(id, width, height);
    });
}

void PhotoLibrary::refreshFromDatabase()
{
    PhotoRepository repo;
    QVector<PhotoRecord> refreshed;
    const auto selected = selectedIds();
    for (PhotoRecord p : std::as_const(m_photos)) {
        const PhotoRecord db = repo.findById(p.id);
        if (db.id.isEmpty()) continue;
        // 仅写 RAW 时，主 JPG 的 XMP 不代表用户看到的星级，改从伴生 RAW 读取。
        if (m_pairTarget == 2 && !db.companionPath.isEmpty()) {
            p = db;
            p.rating = XmpMetadata::read(db.companionPath).rating;
        } else {
            p = db;
        }
        refreshed.push_back(p);
    }
    beginResetModel();
    m_photos = std::move(refreshed);
    rebuildRows();
    m_selected.clear();
    for (const auto &id : selected) {
        const int row = rowForId(id);
        if (row >= 0) m_selected.insert(row);
    }
    endResetModel();
    emit photosChanged();
    emit selectionChanged();
}

QVector<PhotoRecord> PhotoLibrary::photos() const { return m_photos; }

} // namespace pixora
