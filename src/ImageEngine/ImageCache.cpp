#include "ImageCache.h"
#include "ImageDecodeTask.h"

#include <algorithm>
#include <utility>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>
#include <QThread>

namespace pixora {

// 预览解码上限：长边 2560 足够 4K 屏幕全屏显示，同时把解码耗时控制住
static constexpr int kPreviewMaxEdge = 2560;

ImageCache::ImageCache(QObject *parent)
    : QObject(parent)
    , m_memory(256)
{
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 6));
}

ImageCache::~ImageCache()
{
    cancelPending();
    m_pool.waitForDone();
}

// 缓存子目录不能通过符号链接或 Windows 联接点指向照片目录。
static bool safeCacheRoot(const QString &path)
{
    if (path.isEmpty()) return false;
    const QDir root(path);
    for (const auto &name : {QStringLiteral("thumbs-v2"), QStringLiteral("previews-v2")}) {
        const QFileInfo info(root.filePath(name));
        if (!info.isDir() || info.isSymLink() || info.isJunction()) return false;
    }
    return true;
}

void ImageCache::configure(const QString &diskDir, int memoryLimitMB, int diskLimitMB)
{
    cancelPending();
    m_pool.waitForDone();
    QMutexLocker locker(&m_mutex);
    m_diskDir = diskDir;
    m_diskBytes = -1;
    m_diskLimitBytes = qMax(0, diskLimitMB) * 1024LL * 1024;
    m_memory.clear();
    m_memory.setMaxCost(qBound(0, memoryLimitMB, 2047) * 1024 * 1024);
    if (diskDir.isEmpty() || !m_diskLimitBytes) m_diskDir.clear();
    if (!m_diskDir.isEmpty()) {
        QDir dir(diskDir);
        dir.mkpath(QStringLiteral("thumbs-v2"));
        dir.mkpath(QStringLiteral("previews-v2"));
        if (!safeCacheRoot(diskDir)) m_diskDir.clear();
    }
}

void ImageCache::requestThumbnail(const PhotoRecord &photo, const QSize &size)
{
    submit(photo, size.isEmpty() ? QSize(320, 320) : size, false);
}

void ImageCache::requestPreview(const PhotoRecord &photo)
{
    submit(photo, QSize(kPreviewMaxEdge, kPreviewMaxEdge), true);
}

QImage ImageCache::previewFor(const QString &photoId) const
{
    const QString key = QStringLiteral("full:") + photoId;
    {
        QMutexLocker locker(&m_mutex);
        if (auto *cached = m_memory.object(key)) return cached->image;
    }
    const auto path = previewDiskPath(photoId);
    if (path.isEmpty()) return {};
    // QML 的异步 provider 也能跨会话读盘。慢磁盘不能阻塞其他缓存命中。
    QImage image(path);
    if (image.isNull()) return {};
    QMutexLocker locker(&m_mutex);
    if (auto *cached = m_memory.object(key)) return cached->image;
    m_memory.insert(key, new Entry{image, image.size()}, image.sizeInBytes());
    return image;
}

QString ImageCache::previewDiskPath(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (m_diskDir.isEmpty() || photoId.isEmpty() || photoId.contains('/') ||
        photoId.contains('\\') || photoId.contains(':')) return {};
    return QDir(m_diskDir).filePath(QStringLiteral("previews-v2/") + photoId + QStringLiteral(".jpg"));
}

void ImageCache::preloadNeighbors(const QVector<PhotoRecord> &photos, int currentIndex, int radius)
{
    if (photos.isEmpty()) return;
    const int lo = qMax(0, currentIndex - radius);
    const int hi = qMin(photos.size() - 1, currentIndex + radius);
    for (int i = lo; i <= hi; ++i) {
        if (i == currentIndex) continue;
        requestThumbnail(photos.at(i), QSize(480, 480));
    }
}

void ImageCache::cancelPending()
{
    QMutexLocker locker(&m_mutex);
    m_pool.clear();
    m_pending.clear();
    m_generations.clear();
    notifyPendingChangedLocked();
}

QImage ImageCache::cachedThumbnail(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (auto *entry = m_memory.object(photoId)) return entry->image;
    return QImage();
}

QString ImageCache::thumbnailPath(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (m_diskDir.isEmpty() || photoId.isEmpty() || photoId.contains('/') ||
        photoId.contains('\\') || photoId.contains(':')) return {};
    return QDir(m_diskDir).filePath(QStringLiteral("thumbs-v2/") + photoId + QStringLiteral(".png"));
}

int ImageCache::memoryBytes() const
{
    QMutexLocker locker(&m_mutex);
    return m_memory.totalCost();
}

int ImageCache::diskCount() const
{
    QMutexLocker locker(&m_mutex);
    if (m_diskDir.isEmpty()) return 0;
    return static_cast<int>(QDir(QDir(m_diskDir).filePath(QStringLiteral("thumbs-v2"))).entryList({ QStringLiteral("*.png") }).size());
}

// 同一照片从列表切换到大图时允许升级清晰度，较小请求不能覆盖较大的结果。
static bool covers(const QSize &cached, const QSize &target)
{
    return cached.width() >= target.width() && cached.height() >= target.height();
}

void ImageCache::submit(const PhotoRecord &photo, const QSize &size, bool highRes)
{
    const auto key = highRes ? QStringLiteral("full:") + photo.id : photo.id;
    QMutexLocker locker(&m_mutex);
    if (auto *cached = m_memory.object(key); cached && (highRes || covers(cached->target, size))) {
        const QImage image = cached->image;
        locker.unlock();
        emit imageReady(photo.id, image, highRes);
        return;
    }
    if (covers(m_pending.value(key), size)) return;
    const quint64 generation = ++m_counter;
    m_generations.insert(key, generation);
    m_pending.insert(key, size);
    notifyPendingChangedLocked();
    const int priority = highRes ? 2 : (isRawFormat(photo.format) ? 0 : 1);
    m_pool.start([this, photo, size, highRes, generation]() {
        decode(photo, size, highRes, generation);
    }, priority);
}

void ImageCache::decode(PhotoRecord photo, QSize size, bool highRes, quint64 generation)
{
    const QString key = highRes ? QStringLiteral("full:") + photo.id : photo.id;
    auto current = [this, key, generation]() {
        QMutexLocker locker(&m_mutex);
        return m_generations.value(key) == generation;
    };
    if (!current()) return;
    const QString path = highRes ? previewDiskPath(photo.id) : thumbnailPath(photo.id);
    auto deliver = [this, id = photo.id, highRes, generation](const QImage &image) {
        QMetaObject::invokeMethod(this, [this, id, image, highRes, generation]() {
            onDecoded(id, image, highRes, generation);
        }, Qt::QueuedConnection);
    };
    if (!path.isEmpty() && QFile::exists(path)) {
        const QImage cached(path);
        const int edge = qMax(cached.width(), cached.height());
        if (!cached.isNull() && (highRes || edge >= qMax(size.width(), size.height()) ||
                                (photo.width > 0 && photo.height > 0 && edge >= qMax(photo.width, photo.height)))) {
            deliver(cached);
            return;
        }
    }
    if (!current()) return;
    // 在工作线程完成读取、解码和原子落盘，只把结果发回界面线程。
    ImageDecodeTask task(photo.id, photo.path, size, highRes, generation);
    connect(&task, &ImageDecodeTask::failed, this, &ImageCache::onFailed, Qt::QueuedConnection);
    connect(&task, &ImageDecodeTask::decoded, &task, [&](const QString &, const QImage &image) {
        if (!current()) return;
        if (!path.isEmpty() && m_diskLimitBytes > 0) {
            saveToDisk(path, image, highRes, key, generation);
        }
        deliver(image);
    }, Qt::DirectConnection);
    task.run();
}

int ImageCache::pendingTasks() const
{
    QMutexLocker locker(&m_mutex);
    return m_pending.size();
}

void ImageCache::notifyPendingChangedLocked()
{
    if (m_notificationQueued) return;
    m_notificationQueued = true;
    QMetaObject::invokeMethod(this, [this]() {
        QMutexLocker locker(&m_mutex);
        m_notificationQueued = false;
        const int pending = m_pending.size();
        locker.unlock();
        emit pendingTasksChanged(pending);
    }, Qt::QueuedConnection);
}

void ImageCache::onDecoded(const QString &photoId, const QImage &image, bool highRes, quint64 generation)
{
    {
        QMutexLocker locker(&m_mutex);
        const QString key = highRes ? QStringLiteral("full:") + photoId : photoId;
        if (m_generations.value(key) != generation) return;
        m_generations.remove(key);
        const QSize target = m_pending.take(key);
        m_memory.insert(key, new Entry{image, target}, image.sizeInBytes());
        notifyPendingChangedLocked();
    }
    emit imageReady(photoId, image, highRes);
}

void ImageCache::onFailed(const QString &photoId, const QString &error, quint64 generation)
{
    bool highRes = false;
    {
        QMutexLocker locker(&m_mutex);
        const QString previewKey = QStringLiteral("full:") + photoId;
        QString hitKey;
        if (m_generations.value(previewKey, 0) == generation) hitKey = previewKey;
        else if (m_generations.value(photoId, 0) == generation) hitKey = photoId;
        else return;
        highRes = hitKey == previewKey;
        m_pending.remove(hitKey);
        m_generations.remove(hitKey);
        notifyPendingChangedLocked();
    }
    emit imageFailed(photoId, error, highRes);
}

void ImageCache::saveToDisk(const QString &path, const QImage &image, bool highRes,
                            const QString &key, quint64 generation)
{
    // 各工作线程独立压缩临时文件，只有提交与预算统计需要串行。
    if (!safeCacheRoot(m_diskDir) || QFileInfo(path).isSymLink()) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    if (!image.save(&file, highRes ? "JPG" : "PNG", highRes ? 88 : -1)) return;
    QMutexLocker diskLock(&m_diskMutex);
    {
        QMutexLocker locker(&m_mutex);
        if (m_generations.value(key) != generation) return;
    }
    const qint64 oldSize = QFileInfo(path).size();
    const auto bytes = file.size();
    if (!file.commit()) return;
    if (m_diskBytes >= 0) m_diskBytes += bytes - oldSize;
    evictDiskIfNeeded();
}

void ImageCache::evictDiskIfNeeded()
{
    // 第一次写入建立占用量，之后只在越过预算时重扫。留 10% 余量避免反复排序。
    if (m_diskBytes >= 0 && m_diskBytes <= m_diskLimitBytes) return;
    if (!safeCacheRoot(m_diskDir)) return;
    const QDir root(m_diskDir);
    auto files = QDir(root.filePath("thumbs-v2")).entryInfoList({"*.png"}, QDir::Files, QDir::Unsorted);
    files += QDir(root.filePath("previews-v2")).entryInfoList({"*.jpg"}, QDir::Files, QDir::Unsorted);
    // 只清理 FileScanner 生成的十六进制文件名。跳过用户放入的图片与链接。
    static const QRegularExpression cacheId(QStringLiteral("^[0-9a-f]{40}$"));
    files.removeIf([](const QFileInfo &file) {
        return file.isSymLink() || !cacheId.match(file.completeBaseName()).hasMatch();
    });
    m_diskBytes = 0;
    for (const auto &file : std::as_const(files)) m_diskBytes += file.size();
    if (m_diskBytes <= m_diskLimitBytes) return;
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() < b.lastModified();
    });
    for (const auto &file : std::as_const(files)) {
        if (m_diskBytes <= m_diskLimitBytes * 9 / 10) break;
        const auto bytes = file.size();
        if (QFile::remove(file.absoluteFilePath())) m_diskBytes -= bytes;
    }
}

} // namespace pixora
