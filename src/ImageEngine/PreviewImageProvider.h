#pragma once

#include "ImageCache.h"

#include <QImage>
#include <QQuickImageProvider>

namespace pixora {

// 预览图提供者：QML 通过 image://pixora/<photoId>?t=<version> 取图。
// 图片来自 ImageCache 的内存 / 磁盘预览缓存（已按 EXIF 方向矫正、长边限幅 2560），
// 未就绪时返回 1×1 透明占位，由 QML 的低清缩略图层兜底——UI 永不阻塞。
class PreviewImageProvider : public QQuickImageProvider
{
public:
    explicit PreviewImageProvider(ImageCache *cache)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , m_cache(cache)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        Q_UNUSED(requestedSize)
        QString photoId = id;
        const int query = photoId.indexOf(QLatin1Char('?'));
        if (query >= 0) photoId = photoId.left(query);

        QImage image = m_cache ? m_cache->previewFor(photoId) : QImage();
        if (image.isNull()) {
            image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
        }
        if (size) *size = image.size();
        return image;
    }

private:
    ImageCache *m_cache = nullptr;
};

} // namespace pixora
