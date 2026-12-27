#include "FolderTreeModel.h"
#include "FileScanner.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

namespace pixora {

FolderTreeModel::FolderTreeModel(QObject *parent) : QAbstractListModel(parent) {}

FolderTreeModel::~FolderTreeModel()
{
    if (m_cancel) m_cancel->store(true);
}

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
    if (m_cancel) m_cancel->store(true);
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
    if (m_cancel) m_cancel->store(true);
    if (m_entries.isEmpty()) return;
    auto token = std::make_shared<std::atomic_bool>(false);
    m_cancel = token;
    auto *watcher = new QFutureWatcher<QVector<int>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, token, watcher]() {
        watcher->deleteLater();
        if (token->load()) return;
        const auto counts = watcher->result();
        for (int i = 0; i < counts.size(); ++i) m_entries[i].photoCount = counts.at(i);
        emit dataChanged(index(0), index(m_entries.size() - 1), { PhotoCountRole });
    });
    watcher->setFuture(QtConcurrent::run([entries = m_entries, token]() {
        QStringList filters;
        for (const auto &ext : FileScanner::supportedExtensions())
            filters.append(QStringLiteral("*.%1").arg(ext));
        QVector<int> counts;
        counts.reserve(entries.size());
        for (const auto &entry : entries) {
            if (token->load()) break;
            // 不主动枚举 macOS 受保护的子目录。
            if (!entry.isRoot && FileScanner::isTccProtectedFolder(entry.path)) {
                counts.append(-1);
                continue;
            }
            QDirIterator files(entry.path, filters, QDir::Files | QDir::Readable);
            int count = 0;
            while (!token->load() && files.hasNext()) {
                files.next();
                ++count;
            }
            counts.append(count);
        }
        return counts;
    }));
}

QString FolderTreeModel::root() const { return m_root; }

} // namespace pixora
