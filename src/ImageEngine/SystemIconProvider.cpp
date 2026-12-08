#include "SystemIconProvider.h"

#include <QPainter>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace pixora {

#ifdef Q_OS_WIN

// Windows：资源管理器风格目录图标（SHGetFileInfo，CI 已验证通过）
QImage nativeSystemIcon(const QString &kind)
{
    // drive / volume / computer：先尝试盘符根路径（拿到硬盘/磁盘图标）
    if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
        || kind == QStringLiteral("computer")) {
        SHFILEINFOW sfi = {};
        HRESULT hr = SHGetFileInfoW(L"C:\\", 0, &sfi, sizeof(sfi),
                                    SHGFI_ICON | SHGFI_LARGEICON);
        if (SUCCEEDED(hr) && sfi.hIcon) {
            ICONINFO info = {};
            if (GetIconInfo(sfi.hIcon, &info)) {
                BITMAP bmp = {};
                QImage result;
                if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bmp), &bmp)) {
                    result = QImage(bmp.bmWidth, bmp.bmHeight,
                                    QImage::Format_ARGB32_Premultiplied);
                    result.fill(Qt::transparent);
                    GetDIBits(GetDC(nullptr), info.hbmColor, 0, bmp.bmHeight,
                              result.bits(),
                              reinterpret_cast<BITMAPINFO *>(&bmp), DIB_RGB_COLORS);
                }
                if (info.hbmColor) DeleteObject(info.hbmColor);
                if (info.hbmMask)  DeleteObject(info.hbmMask);
                DestroyIcon(sfi.hIcon);
                if (!result.isNull()) return result;
            }
            DestroyIcon(sfi.hIcon);
        }
        // fallback: FILE_ATTRIBUTE_DRIVE
        SHFILEINFOW sfi2 = {};
        if (SUCCEEDED(SHGetFileInfoW(L"", FILE_ATTRIBUTE_DRIVE, &sfi2, sizeof(sfi2),
                                     SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES))
            && sfi2.hIcon) {
            ICONINFO info = {};
            if (GetIconInfo(sfi2.hIcon, &info)) {
                BITMAP bmp = {};
                QImage result;
                if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bmp), &bmp)) {
                    result = QImage(bmp.bmWidth, bmp.bmHeight,
                                    QImage::Format_ARGB32_Premultiplied);
                    result.fill(Qt::transparent);
                    GetDIBits(GetDC(nullptr), info.hbmColor, 0, bmp.bmHeight,
                              result.bits(),
                              reinterpret_cast<BITMAPINFO *>(&bmp), DIB_RGB_COLORS);
                }
                if (info.hbmColor) DeleteObject(info.hbmColor);
                if (info.hbmMask)  DeleteObject(info.hbmMask);
                DestroyIcon(sfi2.hIcon);
                if (!result.isNull()) return result;
            }
            DestroyIcon(sfi2.hIcon);
        }
    }

    // 通用目录图标（home/desktop/download/documents/pictures/movies/folder/folder-open）
    SHFILEINFOW sfi = {};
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
    if (info.hbmMask)  DeleteObject(info.hbmMask);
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

// 矢量兜底图标 —— native 取不到 / qrc 没有时，用 QPainter 直接手绘
// 只用到 QPainter/QImage（已有 include），不引入任何新头文件
static QImage paintFallbackIcon(const QString &kind)
{
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    const QColor body(0x3A, 0x7A, 0xC4);
    const QColor tab(0x5B, 0x93, 0xCF);
    const QColor gray(0x88, 0x92, 0xA4);

    if (kind == QStringLiteral("home")) {
        // 小房子（三角屋顶用 drawPolygon）
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x6B, 0xB3, 0x7B));
        QPoint pts[3] = { QPoint(16, 2), QPoint(4, 14), QPoint(28, 14) };
        p.drawPolygon(pts, 3);
        p.setBrush(body);
        p.drawRoundedRect(5, 14, 22, 15, 2, 2);
        p.setBrush(QColor(0xFF, 0xA7, 0x26));
        p.drawRoundedRect(14, 19, 5, 10, 1, 1);
    } else if (kind == QStringLiteral("desktop")) {
        p.setBrush(gray);
        p.drawRoundedRect(3, 5, 26, 17, 2, 2);
        p.setBrush(QColor(0x1E, 0x29, 0x3B));
        p.drawRoundedRect(5, 7, 22, 13, 1, 1);
        p.setBrush(gray);
        p.drawRect(13, 22, 6, 3);
        p.drawRect(9, 25, 14, 1);
    } else if (kind == QStringLiteral("download")) {
        p.setBrush(body);
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(tab);
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(Qt::white);
        p.drawRect(15, 12, 2, 10);
        QPoint arr[3] = { QPoint(11, 17), QPoint(19, 17), QPoint(15, 23) };
        p.drawPolygon(arr, 3);
    } else if (kind == QStringLiteral("documents")) {
        p.setBrush(QColor(0xE8, 0xEA, 0xEF));
        p.drawRoundedRect(5, 4, 20, 24, 2, 2);
        p.setBrush(QColor(0x3A, 0x7A, 0xC4));
        p.drawRect(8, 10, 14, 1);
        p.drawRect(8, 13, 14, 1);
        p.drawRect(8, 16, 10, 1);
    } else if (kind == QStringLiteral("pictures")) {
        p.setBrush(body);
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(tab);
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(QColor(0x4A, 0xC7, 0x6B));
        p.drawRoundedRect(7, 14, 18, 10, 1, 1);
        p.setBrush(QColor(0x2E, 0x8B, 0x4C));
        QPoint peak[3] = { QPoint(9, 22), QPoint(14, 16), QPoint(19, 22) };
        p.drawPolygon(peak, 3);
        p.setBrush(QColor(0xFF, 0xA7, 0x26));
        p.drawEllipse(20, 12, 4, 4);
    } else if (kind == QStringLiteral("movies")) {
        p.setBrush(QColor(0x1A, 0x1A, 0x22));
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(QColor(0x1A, 0x1A, 0x22));
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(gray);
        for (int y = 11; y <= 22; y += 4)
            for (int x = 5; x <= 25; x += 4)
                p.drawRect(x, y, 2, 2);
    } else if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
               || kind == QStringLiteral("computer")) {
        p.setBrush(QColor(0x4A, 0x52, 0x64));
        p.drawRoundedRect(2, 11, 28, 10, 2, 2);
        p.setBrush(QColor(0x88, 0x92, 0xA4));
        p.drawRoundedRect(2, 9, 28, 3, 1, 1);
        p.setBrush(QColor(0x22, 0x8F, 0x4A));
        p.drawEllipse(24, 15, 2, 2);
    } else {
        // 默认：蓝色文件夹
        p.setBrush(body);
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(tab);
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
    }
    return img;
}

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
        // native 取不到时先试 qrc 资源（folder/folder-open），
        // 再失败则用 QPainter 矢量兜底（覆盖所有 kind），
        // 彻底消除"异常图标/没有图标"观感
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
                img = paintFallbackIcon(kind);
        }
        m_cache.insert(kind, img);
    }
    if (requestedSize.isValid() && requestedSize.width() > 0)
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (size) *size = img.size();
    return img;
}

} // namespace pixora
