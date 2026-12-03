#include "ImageCache.h"
#include "ImageDecodeTask.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QThread>

namespace pixora {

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
        }
    }
    if (hit) { emit imageReady(photo.id, cachedImage, true); return; }
    submit(photo, QSize(), true, 0);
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
    for (const QString &id : m_pending)
        m_generations[id] = ++m_counter;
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
    return QDir(m_diskDir).filePath(photoId + QStringLiteral(".png"));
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
    return static_cast<int>(QDir(m_diskDir).entryList({ QStringLiteral("*.png") }).size());
}

void ImageCache::submit(const PhotoRecord &photo, const QSize &size, bool highRes, quint64)
{
    quint64 generation;
    {
        QMutexLocker locker(&m_mutex);
        generation = ++m_counter;
        m_generations[photo.id] = generation;
        m_pending.insert(photo.id);
    }

    ImageDecodeTask *task = new ImageDecodeTask(photo.id, photo.path, size, highRes, generation);
    connect(task, &ImageDecodeTask::decoded, this, &ImageCache::onDecoded, Qt::QueuedConnection);
    connect(task, &ImageDecodeTask::failed, this, &ImageCache::onFailed, Qt::QueuedConnection);
    m_pool.start(task);
}

void ImageCache::onDecoded(const QString &photoId, const QImage &image, bool highRes, quint64 generation)
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_generations.value(photoId, 0) != generation) return;   // 过期任务丢弃
        m_pending.remove(photoId);
        const QString key = highRes ? QStringLiteral("full:") + photoId : photoId;
        m_memory.insert(key, new QImage(image), static_cast<int>(image.sizeInBytes()));
        if (!highRes) saveToDisk(photoId, image);
    }
    emit imageReady(photoId, image, highRes);
}

void ImageCache::onFailed(const QString &photoId, const QString &error, quint64 generation)
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_generations.value(photoId, 0) != generation) return;
        m_pending.remove(photoId);
    }
    emit imageFailed(photoId, error);
}

bool ImageCache::loadFromDisk(const QString &photoId, const QSize &size, QImage &outImage)
{
    // 调用者已持有 m_mutex；不在此处 emit 信号，避免持锁回调导致死锁。
    if (m_diskDir.isEmpty()) return false;
    const QString path = QDir(m_diskDir).filePath(photoId + QStringLiteral(".png"));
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
    const QString path = QDir(m_diskDir).filePath(photoId + QStringLiteral(".png"));
    if (QFile::exists(path)) return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    image.save(&file, "PNG");
    file.commit();
    evictDiskIfNeeded();
}

void ImageCache::evictDiskIfNeeded()
{
    // 调用者已持有 m_mutex；简单容量淘汰：超过上限时按修改时间删除最旧缓存
    const QDir dir(m_diskDir);
    QFileInfoList files = dir.entryInfoList({ QStringLiteral("*.png") }, QDir::Files, QDir::Time);
    qint64 total = 0;
    for (const QFileInfo &fi : files) total += fi.size();
    while (total > m_diskLimitBytes && !files.isEmpty()) {
        const QFileInfo oldest = files.takeLast();
        total -= oldest.size();
        QFile::remove(oldest.absoluteFilePath());
    }
}

} // namespace pixora
