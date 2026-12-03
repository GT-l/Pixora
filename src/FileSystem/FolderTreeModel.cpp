#include "FolderTreeModel.h"
#include "FileScanner.h"

#include <QFileInfo>

namespace pixora {

FolderTreeModel::FolderTreeModel(QObject *parent) : QAbstractListModel(parent) {}

int FolderTreeModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant FolderTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return QVariant();
    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case PathRole:      return e.path;
    case NameRole:      return e.name;
    case PhotoCountRole:return e.photoCount;
    case IsRootRole:    return e.isRoot;
    default:            return QVariant();
    }
}

QHash<int, QByteArray> FolderTreeModel::roleNames() const
{
    return {
        { PathRole, "path" },
        { NameRole, "name" },
        { PhotoCountRole, "photoCount" },
        { IsRootRole, "isRoot" }
    };
}

void FolderTreeModel::setRoot(const QString &path)
{
    beginResetModel();
    m_entries.clear();
    m_root = path;
    if (!path.isEmpty()) {
        m_entries.push_back({ path, QFileInfo(path).fileName().isEmpty() ? path : QFileInfo(path).fileName(), 0, true });
        const QDir dir(path);
        const QStringList subs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
        for (const QString &name : subs)
            m_entries.push_back({ dir.filePath(name), name, 0, false });
    }
    endResetModel();
}

QString FolderTreeModel::pathAt(int row) const
{
    if (row < 0 || row >= m_entries.size()) return QString();
    return m_entries.at(row).path;
}

void FolderTreeModel::refreshCounts()
{
    const QStringList exts = FileScanner::supportedExtensions();
    for (int i = 0; i < m_entries.size(); ++i) {
        // 不对 macOS 受保护子目录做主动枚举（否则打开主目录就会连续弹 TCC 授权框）
        if (i > 0 && FileScanner::isTccProtectedFolder(m_entries.at(i).path)) {
            m_entries[i].photoCount = -1;
            emit dataChanged(index(i), index(i), { PhotoCountRole });
            continue;
        }
        const QDir dir(m_entries.at(i).path);
        const QStringList files = dir.entryList(exts.isEmpty() ? QStringList() : [&exts]() {
            QStringList f;
            for (const QString &e : exts) f << QStringLiteral("*.%1").arg(e);
            return f;
        }(), QDir::Files | QDir::Readable, QDir::NoSort);
        m_entries[i].photoCount = files.size();
        emit dataChanged(index(i), index(i), { PhotoCountRole });
    }
}

QString FolderTreeModel::root() const { return m_root; }

} // namespace pixora
