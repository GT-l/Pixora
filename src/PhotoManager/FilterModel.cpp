#include "FilterModel.h"
#include "PhotoLibrary.h"

namespace pixora {

FilterModel::FilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0, Qt::AscendingOrder);
    // 源模型重置 / 行数变化时同步刷新 count，QML 可安全绑定
    connect(this, &QAbstractItemModel::modelReset, this, &FilterModel::filterChanged);
    connect(this, &QAbstractItemModel::rowsInserted, this, &FilterModel::filterChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &FilterModel::filterChanged);
}

int FilterModel::minRating() const { return m_minRating; }
int FilterModel::colorLabel() const { return m_colorLabel; }
QString FilterModel::format() const { return m_format; }
QString FilterModel::searchText() const { return m_searchText; }
int FilterModel::reviewState() const { return m_reviewState; }
bool FilterModel::active() const
{
    return m_minRating > 0 || m_colorLabel != 0 || m_reviewState >= 0 ||
           !m_format.isEmpty() || !m_searchText.isEmpty();
}
int FilterModel::count() const { return rowCount(); }
SortKey FilterModel::sortKey() const { return m_sortKey; }
int FilterModel::sortKeyInt() const { return static_cast<int>(m_sortKey); }
bool FilterModel::ascending() const { return m_ascending; }

void FilterModel::setMinRating(int value)
{
    if (m_minRating == value) return;
    m_minRating = qBound(0, value, 5);
    invalidateFilter();
    emit filterChanged();
}

void FilterModel::setColorLabel(int value)
{
    if (m_colorLabel == value) return;
    m_colorLabel = qBound(0, value, 6);
    invalidateFilter();
    emit filterChanged();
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
    m_colorLabel = 0;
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

bool FilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QAbstractItemModel *src = sourceModel();
    if (!src) return false;
    const QModelIndex idx = src->index(sourceRow, 0, sourceParent);

    if (m_minRating > 0 &&
        src->data(idx, PhotoLibrary::RatingRole).toInt() < m_minRating)
        return false;

    if (m_colorLabel != 0 &&
        src->data(idx, PhotoLibrary::ColorRole).toInt() != m_colorLabel)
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
