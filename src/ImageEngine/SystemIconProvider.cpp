#include "SystemIconProvider.h"

#include <QPainter>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace pixora {

#ifdef Q_OS_WIN

// Windows：资源管理器风格目录图标（SHGetFileInfo，不依赖 QtWidgets）
QImage nativeSystemIcon(const QString &kind)
{
    // 下载/文档等特殊目录 Windows 没有独立的 shell 图标，统一用目录图标
    SHFILEINFOW sfi = {};
    const DWORD attrs = FILE_ATTRIBUTE_DIRECTORY;
    HRESULT hr = SHGetFileInfoW(L"", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi),
                                SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES);
    if (FAILED(hr) || sfi.hIcon == nullptr)
        return QImage();

    ICONINFO info = {};
    if (!GetIconInfo(sfi.hIcon, &info)) {
        DestroyIcon(sfi.hIcon);
        return QImage();
    }
    BITMAP bmp = {};
    QImage colorImg;
    if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bmp), &bmp)) {
        colorImg = QImage(bmp.bmWidth, bmp.bmHeight, QImage::Format_ARGB32_Premultiplied);
        const int copied = GetDIBits(GetDC(nullptr), info.hbmColor, 0, bmp.bmHeight,
                                     colorImg.bits(),
                                     reinterpret_cast<BITMAPINFO *>(&bmp), DIB_RGB_COLORS);
        if (copied == 0) colorImg = QImage();
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    DestroyIcon(sfi.hIcon);
    return colorImg;
}

#else

// 非 Windows 桌面（如 Linux 构建）：简单矢量文件夹兜底
QImage nativeSystemIcon(const QString &)
{
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x8A, 0x99, 0xAE));
    p.drawRoundedRect(3, 9, 26, 17, 3, 3);
    p.setBrush(QColor(0xB2, 0xC3, 0xD8));
    p.drawRoundedRect(3, 6, 12, 6, 2, 2);
    return img;
}

#endif

SystemIconProvider::SystemIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage SystemIconProvider::requestImage(const QString &id, QSize *size,
                                        const QSize &requestedSize)
{
    const QString kind = id.section(QLatin1Char('/'), 0, 0);
    QImage img = m_cache.value(kind);
    if (img.isNull()) {
        img = nativeSystemIcon(kind);
        // v1.5.1：native 取不到时从 qrc 加载设计风格图标兜底，
        // 避免 TCC 权限/路径不可达导致透明占位图（"异常图"观感）
        if (img.isNull()) {
            QString qrcPath;
            if (kind == QStringLiteral("folder-open"))
                qrcPath = QStringLiteral(":/icons/folder-open.png");
            else if (kind == QStringLiteral("folder"))
                qrcPath = QStringLiteral(":/icons/folder.png");
            if (!qrcPath.isEmpty()) {
                QImage fallback(qrcPath);
                if (!fallback.isNull())
                    img = fallback;
            }
            if (img.isNull())
                img = QImage(32, 32, QImage::Format_ARGB32_Premultiplied);
        }
        m_cache.insert(kind, img);
    }
    if (requestedSize.isValid() && requestedSize.width() > 0)
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (size) *size = img.size();
    return img;
}

} // namespace pixora
