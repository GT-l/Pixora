#pragma once

#include "PixoraTypes.h"

#include <QDate>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariantList>

namespace pixora {

// 组合筛选：星级、颜色、格式、文件名、拍摄日期、修改日期、尺寸。
// 所有条件取交集；一键清除。筛选不修改原始文件。
//
// 星级有两种互斥语义（v1.5.0）：
//   - ratings：精确多选集合（0=未评级，1..5 星），命中集合内任意一档即通过。
//     这是「按星级导出多种星级」需要的语义——旧实现只有单选下拉，
//     界面上根本选不了多档，用户只能导出一档。
//   - minRating：最低星级（rating >= minRating），保留给旧调用方兼容。
// 设置其中一个会清掉另一个，避免两个条件叠加后结果为空。
class FilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(int minRating READ minRating WRITE setMinRating NOTIFY filterChanged)
    Q_PROPERTY(QVariantList ratings READ ratings WRITE setRatings NOTIFY filterChanged)
    Q_PROPERTY(int colorLabel READ colorLabel WRITE setColorLabel NOTIFY filterChanged)
    Q_PROPERTY(QVariantList colorLabels READ colorLabels WRITE setColorLabels NOTIFY filterChanged)
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY filterChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filterChanged)
    Q_PROPERTY(int reviewState READ reviewState WRITE setReviewState NOTIFY filterChanged)
    Q_PROPERTY(bool active READ active NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY filterChanged)
    Q_PROPERTY(int sortKey READ sortKeyInt WRITE setSortKey NOTIFY sortChanged)
    Q_PROPERTY(bool ascending READ ascending WRITE setAscending NOTIFY sortChanged)

public:
    explicit FilterModel(QObject *parent = nullptr);

    int minRating() const;
    // 精确星级集合（0..5），空 = 不限
    QVariantList ratings() const;
    int colorLabel() const;
    // 精确颜色集合（0=无标签，1..6），空 = 不限
    QVariantList colorLabels() const;
    QString format() const;
    QString searchText() const;
    int reviewState() const;
    bool active() const;
    int count() const;
    SortKey sortKey() const;
    int sortKeyInt() const;
    bool ascending() const;

    Q_INVOKABLE void setMinRating(int value);
    Q_INVOKABLE void setRatings(const QVariantList &values);
    // 勾选/取消某一档星级（0=未评级，1..5 星）；用于多选面板
    Q_INVOKABLE void toggleRating(int value);
    Q_INVOKABLE bool hasRating(int value) const;
    Q_INVOKABLE void setColorLabel(int value);
    Q_INVOKABLE void setColorLabels(const QVariantList &values);
    Q_INVOKABLE void toggleColorLabel(int value);
    Q_INVOKABLE bool hasColorLabel(int value) const;
    Q_INVOKABLE void setFormat(const QString &value);
    Q_INVOKABLE void setSearchText(const QString &value);
    Q_INVOKABLE void setReviewState(int value);
    Q_INVOKABLE void setSortKey(int value);
    Q_INVOKABLE void setAscending(bool value);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QVariantMap photoAt(int row) const;
    Q_INVOKABLE QStringList visibleIds() const;
    Q_INVOKABLE QStringList selectedIds() const;
    Q_INVOKABLE void selectAllVisible();
    Q_INVOKABLE void selectRangeVisible(int anchorSource, int proxyRow);
    QVector<PhotoRecord> visiblePhotos(bool selectedOnly) const;

signals:
    void filterChanged();
    void sortChanged();

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    int m_minRating = 0;
    QSet<int> m_ratings;        // 空 = 不限；0 表示「未评级」
    int m_colorLabel = 0;
    QSet<int> m_colorLabels;    // 空 = 不限；0 表示「无标签」
    int m_reviewState = -1;   // -1 = 不限
    QString m_format;
    QString m_searchText;
    SortKey m_sortKey = SortKey::FileName;
    bool m_ascending = true;
};

} // namespace pixora
