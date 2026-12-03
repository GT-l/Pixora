#pragma once

#include "PixoraTypes.h"

#include <QDate>
#include <QSortFilterProxyModel>
#include <QStringList>

namespace pixora {

// 组合筛选：星级、颜色、格式、文件名、拍摄日期、修改日期、尺寸。
// 所有条件取交集；一键清除。筛选不修改原始文件。
class FilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(int minRating READ minRating WRITE setMinRating NOTIFY filterChanged)
    Q_PROPERTY(int colorLabel READ colorLabel WRITE setColorLabel NOTIFY filterChanged)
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
    int colorLabel() const;
    QString format() const;
    QString searchText() const;
    int reviewState() const;
    bool active() const;
    int count() const;
    SortKey sortKey() const;
    int sortKeyInt() const;
    bool ascending() const;

    Q_INVOKABLE void setMinRating(int value);
    Q_INVOKABLE void setColorLabel(int value);
    Q_INVOKABLE void setFormat(const QString &value);
    Q_INVOKABLE void setSearchText(const QString &value);
    Q_INVOKABLE void setReviewState(int value);
    Q_INVOKABLE void setSortKey(int value);
    Q_INVOKABLE void setAscending(bool value);
    Q_INVOKABLE void clear();
    Q_INVOKABLE QVariantMap photoAt(int row) const;
    Q_INVOKABLE QStringList visibleIds() const;

signals:
    void filterChanged();
    void sortChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    int m_minRating = 0;
    int m_colorLabel = 0;
    int m_reviewState = -1;   // -1 = 不限
    QString m_format;
    QString m_searchText;
    SortKey m_sortKey = SortKey::FileName;
    bool m_ascending = true;
};

} // namespace pixora
