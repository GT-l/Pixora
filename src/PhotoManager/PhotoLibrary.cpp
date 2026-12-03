#include "PhotoLibrary.h"
#include "PhotoRepository.h"

#include <QJsonObject>

namespace pixora {

PhotoLibrary::PhotoLibrary(QObject *parent) : QAbstractListModel(parent) {}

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
    m_photos = photos;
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

int PhotoLibrary::rowForId(const QString &id) const
{
    for (int i = 0; i < m_photos.size(); ++i) {
        if (m_photos.at(i).id == id) return i;
    }
    return -1;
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

void PhotoLibrary::selectAll()
{
    m_selected.clear();
    for (int i = 0; i < m_photos.size(); ++i) m_selected.insert(i);
    emit dataChanged(index(0), index(qMax(0, m_photos.size() - 1)), { SelectedRole });
    emit selectionChanged();
}

void PhotoLibrary::clearSelection()
{
    if (m_selected.isEmpty()) return;
    m_selected.clear();
    if (!m_photos.isEmpty())
        emit dataChanged(index(0), index(m_photos.size() - 1), { SelectedRole });
    emit selectionChanged();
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
    const QString id = m_photos.at(row).id;
    const Error err = PhotoRepository().setRating(id, rating);
    if (err) { emit errorOccurred(err.message()); return; }
    m_photos[row].rating = qBound(0, rating, 5);
    emit dataChanged(index(row), index(row), { RatingRole });
}

void PhotoLibrary::applyColor(int row, int color)
{
    if (row < 0 || row >= m_photos.size()) return;
    const QString id = m_photos.at(row).id;
    const ColorLabel label = static_cast<ColorLabel>(qBound(0, color, 6));
    const Error err = PhotoRepository().setColorLabel(id, label);
    if (err) { emit errorOccurred(err.message()); return; }
    m_photos[row].colorLabel = label;
    emit dataChanged(index(row), index(row), { ColorRole });
}

bool PhotoLibrary::setRatingForSelection(int rating)
{
    const auto rows = selectedRows();
    if (rows.isEmpty()) return false;
    for (const int row : rows) applyRating(row, rating);
    return true;
}

bool PhotoLibrary::setColorForSelection(int color)
{
    const auto rows = selectedRows();
    if (rows.isEmpty()) return false;
    for (const int row : rows) applyColor(row, color);
    return true;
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
    for (int row = 0; row < m_photos.size(); ++row) {
        if (m_photos.at(row).id != photoId) continue;
        const auto value = static_cast<ReviewState>(qBound(0, state, 2));
        if (m_photos[row].reviewState == value) return;
        m_photos[row].reviewState = value;
        // 网格/列表/预览按 ReviewStateRole 绑定，dataChanged 后即时刷新
        emit dataChanged(index(row), index(row), { ReviewStateRole });
        return;
    }
}

void PhotoLibrary::refreshFromDatabase()
{
    PhotoRepository repo;
    QVector<PhotoRecord> refreshed;
    for (PhotoRecord p : m_photos) {
        const PhotoRecord db = repo.findById(p.id);
        if (!db.id.isEmpty()) refreshed.push_back(db);
    }
    beginResetModel();
    m_photos = refreshed;
    endResetModel();
    emit photosChanged();
}

QVector<PhotoRecord> PhotoLibrary::photos() const { return m_photos; }

} // namespace pixora
