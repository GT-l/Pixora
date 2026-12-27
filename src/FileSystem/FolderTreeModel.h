#pragma once

#include <QAbstractListModel>
#include <QDir>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <memory>

namespace pixora {

// 文件夹树模型：扫描根目录的直接子目录，点击可切换照片列表。
class FolderTreeModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        PathRole = Qt::UserRole + 1,
        NameRole,
        PhotoCountRole,
        IsRootRole
    };
    Q_ENUM(Roles)

    explicit FolderTreeModel(QObject *parent = nullptr);

    ~FolderTreeModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void setRoot(const QString &path);
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE void refreshCounts();
    QString root() const;

private:
    struct Entry { QString path; QString name; int photoCount = 0; bool isRoot = false; };
    std::shared_ptr<std::atomic_bool> m_cancel;
    QVector<Entry> m_entries;
    QString m_root;
};

} // namespace pixora
