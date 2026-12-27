#pragma once

#include "ImageCache.h"

#include <QImage>
#include <QQuickImageProvider>

namespace pixora {

// 预览图提供者：QML 通过 image://pixora/<photoId>?t=<version> 取图。
// 图片来自 ImageCache 的内存 / 磁盘预览缓存（已按 EXIF 方向矫正、长边限幅 2560）。
//
// v1.4.9 修复：旧版在无缓存时返回 1×1 透明图，QML 的 Image 会把它判定为 Image.Ready，
// 于是「低清缩略图兜底层」(visible: status !== Ready) 被错误隐藏、错误提示也永不显示，
// 用户看到大片空白却查不到原因。现在无缓存时返回**空 QImage**（QML 判定 Error/Loading），
// 由低清缩略图层兜底；解码完成后 AppController 递增 thumbnailVersion 触发 QML 重取。
class PreviewImageProvider : public QQuickImageProvider
{
public:
    explicit PreviewImageProvider(ImageCache *cache)
        : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
        , m_cache(cache)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        QString photoId = id;
        const int query = photoId.indexOf(QLatin1Char('?'));
        if (query >= 0) photoId = photoId.left(query);

        if (!m_cache) return {};
        if (photoId.startsWith(QStringLiteral("thumb/"))) {
            photoId.remove(0, 6);
            QImage image = m_cache->cachedThumbnail(photoId);
            if (image.isNull()) image.load(m_cache->thumbnailPath(photoId));
            if (size) *size = image.size();
            if (!requestedSize.isEmpty() &&
                (image.width() > requestedSize.width() || image.height() > requestedSize.height()))
                return image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            return image;
        }
        const QImage image = m_cache->previewFor(photoId);
        if (size) *size = image.size();
        return image;   // 无缓存返回空图：让 QML 正确进入 Loading/Error，由低清层兜底
    }

private:
    ImageCache *m_cache = nullptr;
};

} // namespace pixora
