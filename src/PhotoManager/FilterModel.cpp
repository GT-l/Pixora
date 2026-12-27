#include "FilterModel.h"
#include "PhotoLibrary.h"

#include <algorithm>

namespace pixora {

FilterModel::FilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    connect(this, &FilterModel::filterChanged, this, [this] {
        auto *library = qobject_cast<PhotoLibrary *>(sourceModel());
        if (!library || !library->selectedCount()) return;
        QSet<int> visible;
        for (int row : library->selectedRows())
            if (mapFromSource(library->index(row)).isValid()) visible.insert(row);
        library->replaceSelection(visible);
    });
    sort(0, Qt::AscendingOrder);
    // 源模型重置 / 行数变化时同步刷新 count，QML 可安全绑定
    connect(this, &QAbstractItemModel::modelReset, this, &FilterModel::filterChanged);
    connect(this, &QAbstractItemModel::rowsInserted, this, &FilterModel::filterChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &FilterModel::filterChanged);
}

int FilterModel::minRating() const { return m_minRating; }
QVariantList FilterModel::ratings() const
{
    // 升序输出，QML 侧可直接判断包含关系
    QVariantList out;
    QList<int> sorted = m_ratings.values();
    std::sort(sorted.begin(), sorted.end());
    for (int r : sorted) out.append(r);
    return out;
}
int FilterModel::colorLabel() const { return m_colorLabel; }

QVariantList FilterModel::colorLabels() const
{
    QVariantList out;
    QList<int> sorted = m_colorLabels.values();
    std::sort(sorted.begin(), sorted.end());
    for (int c : sorted) out.append(c);
    return out;
}
QString FilterModel::format() const { return m_format; }
QString FilterModel::searchText() const { return m_searchText; }
int FilterModel::reviewState() const { return m_reviewState; }
bool FilterModel::active() const
{
    return m_minRating > 0 || !m_ratings.isEmpty() || m_colorLabel != 0 ||
           !m_colorLabels.isEmpty() || m_reviewState >= 0 ||
           !m_format.isEmpty() || !m_searchText.isEmpty();
}
int FilterModel::count() const { return rowCount(); }
SortKey FilterModel::sortKey() const { return m_sortKey; }
int FilterModel::sortKeyInt() const { return static_cast<int>(m_sortKey); }
bool FilterModel::ascending() const { return m_ascending; }

void FilterModel::setMinRating(int value)
{
    const int clamped = qBound(0, value, 5);
    if (m_minRating == clamped && m_ratings.isEmpty()) return;
    m_minRating = clamped;
    m_ratings.clear();   // 两种语义互斥：选了「最低星级」就丢掉精确集合
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setRatings(const QVariantList &values)
{
    QSet<int> next;
    for (const QVariant &v : values) {
        bool ok = false;
        const int r = v.toInt(&ok);
        if (ok && r >= 0 && r <= 5) next.insert(r);
    }
    if (next == m_ratings && m_minRating == 0) return;
    m_ratings = next;
    m_minRating = 0;     // 与最低星级互斥
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::toggleRating(int value)
{
    const int r = qBound(0, value, 5);
    QSet<int> next = m_ratings;
    if (next.contains(r)) next.remove(r);
    else next.insert(r);
    m_ratings = next;
    m_minRating = 0;
    invalidateFilter();
    emit filterChanged();
}

bool FilterModel::hasRating(int value) const
{
    return m_ratings.contains(value);
}

void FilterModel::setColorLabel(int value)
{
    const int clamped = qBound(0, value, 6);
    if (m_colorLabel == clamped && m_colorLabels.isEmpty()) return;
    m_colorLabel = clamped;
    m_colorLabels.clear();   // 单值与集合互斥
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setColorLabels(const QVariantList &values)
{
    QSet<int> next;
    for (const QVariant &v : values) {
        bool ok = false;
        const int c = v.toInt(&ok);
        if (ok && c >= 0 && c <= 6) next.insert(c);
    }
    if (next == m_colorLabels && m_colorLabel == 0) return;
    m_colorLabels = next;
    m_colorLabel = 0;
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::toggleColorLabel(int value)
{
    const int c = qBound(0, value, 6);
    QSet<int> next = m_colorLabels;
    if (next.contains(c)) next.remove(c);
    else next.insert(c);
    m_colorLabels = next;
    m_colorLabel = 0;
    invalidateFilter();
    emit filterChanged();
}

bool FilterModel::hasColorLabel(int value) const
{
    return m_colorLabels.contains(value);
}

void FilterModel::setReviewState(int value)
{
    if (m_reviewState == value) return;
    m_reviewState = value < 0 ? -1 : qBound(0, value, 2);
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setFormat(const QString &value)
{
    if (m_format == value) return;
    m_format = value;
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setSearchText(const QString &value)
{
    if (m_searchText == value) return;
    m_searchText = value;
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setSortKey(int value)
{
    m_sortKey = static_cast<SortKey>(qBound(0, value, 5));
    emit sortChanged();
    invalidate();
}

void FilterModel::setAscending(bool value)
{
    if (m_ascending == value) return;
    m_ascending = value;
    sort(0, m_ascending ? Qt::AscendingOrder : Qt::DescendingOrder);
    emit sortChanged();
}

void FilterModel::clear()
{
    m_minRating = 0;
    m_ratings.clear();
    m_colorLabel = 0;
    m_colorLabels.clear();
    m_reviewState = -1;
    m_format.clear();
    m_searchText.clear();
    invalidateFilter();
    emit filterChanged();
}

QVariantMap FilterModel::photoAt(int row) const
{
    QVariantMap map;
    const QModelIndex idx = index(row, 0);
    if (!idx.isValid()) return map;
    const QAbstractItemModel *src = sourceModel();
    if (!src) return map;
    const QModelIndex s = mapToSource(idx);
    const int sourceRow = s.row();
    const QVariant idVar = src->data(src->index(sourceRow, 0), PhotoLibrary::IdRole);
    const QVariant fileName = src->data(src->index(sourceRow, 0), PhotoLibrary::FileNameRole);
    map.insert(QStringLiteral("photoId"), idVar);
    map.insert(QStringLiteral("fileName"), fileName);
    map.insert(QStringLiteral("sourceRow"), sourceRow);
    return map;
}

QStringList FilterModel::visibleIds() const
{
    QStringList ids;
    if (!sourceModel()) return ids;
    for (int r = 0; r < rowCount(); ++r) {
        const QModelIndex s = mapToSource(index(r, 0));
        ids << sourceModel()->data(s, PhotoLibrary::IdRole).toString();
    }
    return ids;
}

bool FilterModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const auto *library = qobject_cast<const PhotoLibrary *>(sourceModel());
    if (!library) return QSortFilterProxyModel::lessThan(left, right);
    const auto &a = library->recordAt(left.row());
    const auto &b = library->recordAt(right.row());
    switch (m_sortKey) {
    case SortKey::FileSize:
        if (a.fileSize != b.fileSize) return a.fileSize < b.fileSize;
        break;
    case SortKey::Modified:
        if (a.modified != b.modified) return a.modified < b.modified;
        break;
    case SortKey::Dimensions: {
        const qint64 areaA = qint64(a.width) * a.height;
        const qint64 areaB = qint64(b.width) * b.height;
        if (areaA != areaB) return areaA < areaB;
        break;
    }
    case SortKey::Rating:
        if (a.rating != b.rating) return a.rating < b.rating;
        break;
    case SortKey::Captured:
        if (a.captured != b.captured) return a.captured < b.captured;
        break;
    case SortKey::FileName: break;
    }
    const int order = a.fileName.compare(b.fileName, Qt::CaseInsensitive);
    return order ? order < 0 : a.path < b.path;
}

QVector<PhotoRecord> FilterModel::visiblePhotos(bool selectedOnly) const
{
    QVector<PhotoRecord> result;
    const auto *library = qobject_cast<const PhotoLibrary *>(sourceModel());
    if (!library) return result;
    const auto photos = library->photos();
    for (int r = 0; r < rowCount(); ++r) {
        const int row = mapToSource(index(r, 0)).row();
        if (!selectedOnly || library->isSelected(row)) result.append(photos.at(row));
    }
    return result;
}

QStringList FilterModel::selectedIds() const
{
    QStringList ids;
    const auto *library = qobject_cast<const PhotoLibrary *>(sourceModel());
    if (!library) return ids;
    for (int r = 0; r < rowCount(); ++r) {
        const int row = mapToSource(index(r, 0)).row();
        if (library->isSelected(row)) ids.append(library->recordAt(row).id);
    }
    return ids;
}

void FilterModel::selectRangeVisible(int anchorSource, int proxyRow)
{
    auto *library = qobject_cast<PhotoLibrary *>(sourceModel());
    if (!library || proxyRow < 0 || proxyRow >= rowCount()) return;
    const QModelIndex anchor = mapFromSource(library->index(anchorSource));
    const int start = anchor.isValid() ? anchor.row() : proxyRow;
    QSet<int> rows;
    for (int r = qMin(start, proxyRow); r <= qMax(start, proxyRow); ++r)
        rows.insert(mapToSource(index(r, 0)).row());
    library->replaceSelection(rows);
}

void FilterModel::selectAllVisible()
{
    if (rowCount() > 0)
        selectRangeVisible(mapToSource(index(0, 0)).row(), rowCount() - 1);
}

bool FilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QAbstractItemModel *src = sourceModel();
    if (!src) return false;
    const QModelIndex idx = src->index(sourceRow, 0, sourceParent);

    if (m_minRating > 0 &&
        src->data(idx, PhotoLibrary::RatingRole).toInt() < m_minRating)
        return false;

    // 精确多选：命中集合内任意一档即通过（0 = 未评级）
    if (!m_ratings.isEmpty() &&
        !m_ratings.contains(src->data(idx, PhotoLibrary::RatingRole).toInt()))
        return false;

    if (m_colorLabel != 0 &&
        src->data(idx, PhotoLibrary::ColorRole).toInt() != m_colorLabel)
        return false;

    // 精确多选颜色：命中集合内任意一色即通过（0 = 无标签）
    if (!m_colorLabels.isEmpty() &&
        !m_colorLabels.contains(src->data(idx, PhotoLibrary::ColorRole).toInt()))
        return false;

    if (m_reviewState >= 0 &&
        src->data(idx, PhotoLibrary::ReviewStateRole).toInt() != m_reviewState)
        return false;

    if (!m_format.isEmpty() &&
        !src->data(idx, PhotoLibrary::FormatRole).toString().contains(m_format, Qt::CaseInsensitive))
        return false;

    if (!m_searchText.isEmpty() &&
        !src->data(idx, PhotoLibrary::FileNameRole).toString().contains(m_searchText, Qt::CaseInsensitive) &&
        !src->data(idx, PhotoLibrary::PathRole).toString().contains(m_searchText, Qt::CaseInsensitive))
        return false;

    return true;
}

} // namespace pixora
