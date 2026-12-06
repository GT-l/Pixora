#include "ImageCache.h"
#include "ImageDecodeTask.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QThread>

namespace pixora {

// 预览解码上限：长边 2560 足够 4K 屏幕全屏显示，同时把解码耗时控制住
static constexpr int kPreviewMaxEdge = 2560;

ImageCache::ImageCache(QObject *parent)
    : QObject(parent)
    , m_memory(256)
{
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount() / 2));
}

ImageCache::~ImageCache()
{
    m_pool.clear();
    m_pool.waitForDone(1000);
}

void ImageCache::configure(const QString &diskDir, int memoryLimitMB, int diskLimitMB)
{
    QMutexLocker locker(&m_mutex);
    m_diskDir = diskDir;
    m_diskLimitBytes = static_cast<qint64>(diskLimitMB) * 1024 * 1024;
    m_memory.setMaxCost(static_cast<int>(static_cast<qint64>(memoryLimitMB) * 1024 * 1024));
    if (!diskDir.isEmpty()) QDir().mkpath(diskDir);
}

void ImageCache::requestThumbnail(const PhotoRecord &photo, const QSize &size)
{
    const QSize target = size.isValid() ? size : QSize(320, 320);
    QImage diskImage;
    QImage memoryImage;
    bool fromDisk = false, fromMemory = false, duplicated = false;
    {
        QMutexLocker locker(&m_mutex);
        fromDisk = loadFromDisk(photo.id, target, diskImage);
        if (!fromDisk) {
            if (QImage *cached = m_memory.object(photo.id)) {
                memoryImage = *cached;
                fromMemory = true;
            }
            duplicated = m_pending.contains(photo.id);
        }
    }
    if (fromDisk) { emit imageReady(photo.id, diskImage, false); return; }
    if (fromMemory) { emit imageReady(photo.id, memoryImage, false); return; }
    if (duplicated) return;   // 防止重复解码
    submit(photo, target, false, 0);
}

void ImageCache::requestPreview(const PhotoRecord &photo)
{
    QImage cachedImage;
    bool hit = false;
    {
        QMutexLocker locker(&m_mutex);
        if (QImage *cached = m_memory.object(QStringLiteral("full:") + photo.id)) {
            cachedImage = *cached;
            hit = true;
        } else {
            // 磁盘预览缓存：跨会话复用，避免「转一圈回来又转圈」
            const QString diskPath = m_diskDir.isEmpty()
                ? QString()
                : QDir(m_diskDir).filePath(QStringLiteral("previews-v2/")
                                           + photo.id + QStringLiteral(".jpg"));
            if (!diskPath.isEmpty() && QFile::exists(diskPath)) {
                QImage img(diskPath);
                if (!img.isNull()) {
                    m_memory.insert(QStringLiteral("full:") + photo.id, new QImage(img),
                                    static_cast<int>(img.sizeInBytes()));
                    cachedImage = img;
                    hit = true;
                }
            }
        }
        // 同一张图已有解码任务在跑时不要重复提交
        if (!hit && m_pending.contains(QStringLiteral("full:") + photo.id)) return;
    }
    if (hit) { emit imageReady(photo.id, cachedImage, true); return; }
    // 限幅解码（长边 2560）：既能满足屏幕显示，又把解码与内存成本降一个量级
    submit(photo, QSize(kPreviewMaxEdge, kPreviewMaxEdge), true, 0);
}

QImage ImageCache::previewFor(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (QImage *cached = m_memory.object(QStringLiteral("full:") + photoId)) return *cached;
    if (m_diskDir.isEmpty()) return QImage();
    const QString path = QDir(m_diskDir).filePath(QStringLiteral("previews-v2/")
                                                  + photoId + QStringLiteral(".jpg"));
    if (!QFile::exists(path)) return QImage();
    QImage img(path);
    if (img.isNull()) return QImage();
    m_memory.insert(QStringLiteral("full:") + photoId, new QImage(img),
                    static_cast<int>(img.sizeInBytes()));
    return img;
}

QString ImageCache::previewDiskPath(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (m_diskDir.isEmpty()) return QString();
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
    // 递增所有 pending 项的 generation，使过期任务结果被丢弃
    for (const QString &key : m_pending)
        m_generations[key] = ++m_counter;
    m_pending.clear();
}

QImage ImageCache::cachedThumbnail(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (QImage *img = m_memory.object(photoId)) return *img;
    return QImage();
}

QString ImageCache::thumbnailPath(const QString &photoId) const
{
    QMutexLocker locker(&m_mutex);
    if (m_diskDir.isEmpty()) return QString();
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

void ImageCache::submit(const PhotoRecord &photo, const QSize &size, bool highRes, quint64)
{
    quint64 generation;
    const QString pendingKey = highRes ? QStringLiteral("full:") + photo.id : photo.id;
    {
        QMutexLocker locker(&m_mutex);
        generation = ++m_counter;
        m_generations[pendingKey] = generation;
        m_pending.insert(pendingKey);
        ++m_activeTasks;
        const int pending = m_activeTasks;
        QMetaObject::invokeMethod(this, [this, pending]() { emit pendingTasksChanged(pending); },
                                  Qt::QueuedConnection);
    }

    ImageDecodeTask *task = new ImageDecodeTask(photo.id, photo.path, size, highRes, generation);
    connect(task, &ImageDecodeTask::decoded, this, &ImageCache::onDecoded, Qt::QueuedConnection);
    connect(task, &ImageDecodeTask::failed, this, &ImageCache::onFailed, Qt::QueuedConnection);
    // 解码优先级：预览 > 普通 JPEG 缩略图 > RAW 缩略图。
    // RAW 内嵌预览解码最重，排到后面让普通照片先显示出来（渐进加载）。
    const int priority = highRes ? 2 : (isRawFormat(photo.format) ? 0 : 1);
    m_pool.start(task, priority);
}

int ImageCache::pendingTasks() const
{
    QMutexLocker locker(&m_mutex);
    return m_activeTasks;
}

void ImageCache::notifyPendingChangedLocked()
{
    // 调用者已持有 m_mutex；异步发信号避免持锁回调
    const int pending = m_activeTasks;
    QMetaObject::invokeMethod(this, [this, pending]() { emit pendingTasksChanged(pending); },
                              Qt::QueuedConnection);
}

void ImageCache::onDecoded(const QString &photoId, const QImage &image, bool highRes, quint64 generation)
{
    {
        QMutexLocker locker(&m_mutex);
        m_activeTasks = qMax(0, m_activeTasks - 1);
        notifyPendingChangedLocked();
        const QString key = highRes ? QStringLiteral("full:") + photoId : photoId;
        if (m_generations.value(key, 0) != generation) return;   // 过期任务丢弃
        m_pending.remove(key);
        m_memory.insert(key, new QImage(image), static_cast<int>(image.sizeInBytes()));
        if (highRes) savePreviewToDisk(photoId, image);
        else saveToDisk(photoId, image);
    }
    emit imageReady(photoId, image, highRes);
}

void ImageCache::onFailed(const QString &photoId, const QString &error, quint64 generation)
{
    // 关键修复：submit() 用 highRes 决定 pending key（预览 "full:"+id，缩略图裸 id）。
    // 此处旧代码把 key 硬编码成 "full:"+photoId，导致**缩略图**失败时 generation 校验
    // 必然不通过：pending 永久残留（同一照片再也不会重试）、imageFailed 信号丢失、
    // UI 永远停在「无法解析」。必须同时核对两个可能的 key（v1.4.9）。
    {
        QMutexLocker locker(&m_mutex);
        m_activeTasks = qMax(0, m_activeTasks - 1);
        notifyPendingChangedLocked();
        const QString previewKey = QStringLiteral("full:") + photoId;
        QString hitKey;
        if (m_generations.value(previewKey, 0) == generation) hitKey = previewKey;
        else if (m_generations.value(photoId, 0) == generation) hitKey = photoId;
        if (hitKey.isEmpty()) return;   // 过期任务（已被新请求取代）
        m_pending.remove(hitKey);
    }
    emit imageFailed(photoId, error);
}

bool ImageCache::loadFromDisk(const QString &photoId, const QSize &size, QImage &outImage)
{
    // 调用者已持有 m_mutex；不在此处 emit 信号，避免持锁回调导致死锁。
    if (m_diskDir.isEmpty()) return false;
    const QString path = QDir(m_diskDir).filePath(QStringLiteral("thumbs-v2/") + photoId + QStringLiteral(".png"));
    if (!QFile::exists(path)) return false;
    QImage img(path);
    if (img.isNull()) return false;
    if (size.isValid() && img.width() > size.width() && size.width() > 0) {
        const QSize scaled = QSize(size.width(),
                                   qMax(1, static_cast<int>(img.height() * double(size.width()) / img.width())));
        img = img.scaled(scaled, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    m_memory.insert(photoId, new QImage(img), static_cast<int>(img.sizeInBytes()));
    outImage = img;
    return true;
}

void ImageCache::saveToDisk(const QString &photoId, const QImage &image)
{
    // 调用者已持有 m_mutex
    if (m_diskDir.isEmpty() || image.isNull()) return;
    QDir(m_diskDir).mkpath(QStringLiteral("thumbs-v2"));
    const QString path = QDir(m_diskDir).filePath(QStringLiteral("thumbs-v2/") + photoId + QStringLiteral(".png"));
    if (QFile::exists(path)) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    image.save(&file, "PNG");
    file.commit();
    evictDiskIfNeeded();
}

void ImageCache::savePreviewToDisk(const QString &photoId, const QImage &image)
{
    // 调用者已持有 m_mutex
    if (m_diskDir.isEmpty() || image.isNull()) return;
    const QString dir = QDir(m_diskDir).filePath(QStringLiteral("previews-v2"));
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(photoId + QStringLiteral(".jpg"));
    if (QFile::exists(path)) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    image.save(&file, "JPG", 88);
    file.commit();
    evictDiskIfNeeded();
}

void ImageCache::evictDiskIfNeeded()
{
    // 调用者已持有 m_mutex；简单容量淘汰：超过上限时按修改时间删除最旧缓存
    const QDir dir(m_diskDir);
    QFileInfoList files = dir.entryInfoList({ QStringLiteral("*.png") }, QDir::Files, QDir::Time);
    files += QFileInfoList();
    const QDir previewsDir(dir.filePath(QStringLiteral("previews-v2")));
    files += previewsDir.entryInfoList({ QStringLiteral("*.jpg") }, QDir::Files, QDir::Time);
    qint64 total = 0;
    for (const QFileInfo &fi : files) total += fi.size();
    while (total > m_diskLimitBytes && !files.isEmpty()) {
        const QFileInfo oldest = files.takeLast();
        total -= oldest.size();
        QFile::remove(oldest.absoluteFilePath());
    }
}

} // namespace pixora
