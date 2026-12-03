#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QCache>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QThreadPool>

namespace pixora {

// 图片加载与缓存中枢：
// - 内存 LRU 缓存（控制容量）+ 磁盘缩略图缓存
// - 解码在 QThreadPool 中异步执行
// - generation 机制取消过期任务，禁止旧照片加载结果覆盖当前照片
// - 相邻照片预加载
class ImageCache : public QObject
{
    Q_OBJECT
public:
    explicit ImageCache(QObject *parent = nullptr);
    ~ImageCache() override;

    void configure(const QString &diskDir, int memoryLimitMB = 256, int diskLimitMB = 512);

    // 请求缩略图/预览图；结果通过 imageReady 信号返回
    void requestThumbnail(const PhotoRecord &photo, const QSize &size);
    void requestPreview(const PhotoRecord &photo);

    // 预加载相邻照片（仅缩略图，有限数量）
    void preloadNeighbors(const QVector<PhotoRecord> &photos, int currentIndex, int radius = 2);

    // 取消当前批次所有未完成任务
    void cancelPending();

    QImage cachedThumbnail(const QString &photoId) const;
    QString thumbnailPath(const QString &photoId) const;

    // 预览大图（已按 EXIF 方向矫正、限幅解码）：内存 → 磁盘预览缓存
    QImage previewFor(const QString &photoId) const;
    QString previewDiskPath(const QString &photoId) const;
    int memoryBytes() const;
    int diskCount() const;

    // 解码队列中仍在等待/执行的任务数（供界面显示加载进度）
    int pendingTasks() const;

signals:
    void imageReady(const QString &photoId, const QImage &image, bool highRes);
    void imageFailed(const QString &photoId, const QString &error);
    void pendingTasksChanged(int pending);

private slots:
    void onDecoded(const QString &photoId, const QImage &image, bool highRes, quint64 generation);
    void onFailed(const QString &photoId, const QString &error, quint64 generation);

private:
    void submit(const PhotoRecord &photo, const QSize &size, bool highRes, quint64 generation);
    bool loadFromDisk(const QString &photoId, const QSize &size, QImage &outImage);
    void saveToDisk(const QString &photoId, const QImage &image);
    void savePreviewToDisk(const QString &photoId, const QImage &image);
    void evictDiskIfNeeded();
    void notifyPendingChangedLocked();

    mutable QMutex m_mutex;
    mutable QCache<QString, QImage> m_memory;   // previewFor() 为 const，命中时回填内存缓存
    QHash<QString, quint64> m_generations;
    QSet<QString> m_pending;
    QThreadPool m_pool;
    QString m_diskDir;
    qint64 m_diskLimitBytes = 512LL * 1024 * 1024;
    quint64 m_counter = 0;
    int m_activeTasks = 0;   // 已提交未完成（含排队）的解码任务数
};

} // namespace pixora
