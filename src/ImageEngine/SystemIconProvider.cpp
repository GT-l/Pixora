#include "SystemIconProvider.h"

#include <QPainter>
#include <QPolygon>
#include <QDir>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <shellapi.h>
#  include <shobjidl.h>   // SHGetKnownFolderPath / FOLDERID_*
#  include <combaseapi.h> // CoTaskMemFree
#endif

namespace pixora {

#ifdef Q_OS_WIN

// Windows：用 SHGetKnownFolderPath 拿真实 shell 路径 → SHGetFileInfo 取资源管理器风格图标
// （主目录/桌面/下载/图片/文稿/影片/磁盘，每种有独立的 shell 图标）
static QString knownFolderPath(const KNOWNFOLDERID &rfid)
{
    wchar_t *raw = nullptr;
    if (SHGetKnownFolderPath(&rfid, 0, nullptr, &raw) != S_OK || !raw)
        return QString();
    QString p = QString::fromWCharArray(raw);
    CoTaskMemFree(raw);
    return p;
}

// 将 Windows HICON 转为 QImage（带 alpha）
static QImage hiconToQImage(HICON hIcon)
{
    if (!hIcon) return QImage();
    ICONINFO info = {};
    if (!GetIconInfo(hIcon, &info)) return QImage();

    BITMAP bmp = {};
    QImage result;
    if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bmp), &bmp)) {
        result = QImage(bmp.bmWidth, bmp.bmHeight, QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::transparent);
        const int copied = GetDIBits(GetDC(nullptr), info.hbmColor, 0, bmp.bmHeight,
                                     result.bits(),
                                     reinterpret_cast<BITMAPINFO *>(&bmp), DIB_RGB_COLORS);
        if (copied == 0) result = QImage();
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask)  DeleteObject(info.hbmMask);
    return result;
}

// 从路径取 Windows shell 图标
static QImage shellIconForPath(const QString &path)
{
    if (path.isEmpty()) return QImage();
    SHFILEINFOW sfi = {};
    const HRESULT hr = SHGetFileInfoW(path.toStdWString().c_str(), 0, &sfi, sizeof(sfi),
                                     SHGFI_ICON | SHGFI_LARGEICON);
    if (FAILED(hr) || sfi.hIcon == nullptr) return QImage();
    QImage img = hiconToQImage(sfi.hIcon);
    DestroyIcon(sfi.hIcon);
    return img;
}

QImage nativeSystemIcon(const QString &kind)
{
    // 1. 对特定已知位置用 SHGetKnownFolderPath 拿真实 shell 图标
    if (kind == QStringLiteral("home")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Profile));
    }
    if (kind == QStringLiteral("desktop")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Desktop));
    }
    if (kind == QStringLiteral("download")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Downloads));
    }
    if (kind == QStringLiteral("pictures")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Pictures));
    }
    if (kind == QStringLiteral("documents")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Documents));
    }
    if (kind == QStringLiteral("movies")) {
        return shellIconForPath(knownFolderPath(FOLDERID_Videos));
    }
    // 2. drive / volume / computer：对盘符根路径取图标（如 C:\）
    if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
        || kind == QStringLiteral("computer")) {
        // 用 C:\ 作为代表（几乎所有 Windows 都存在）
        QImage img = shellIconForPath(QStringLiteral("C:\\"));
        if (!img.isNull()) return img;
        // 备选：SHGetFileInfo 对 FILE_ATTRIBUTE_DRIVE
        SHFILEINFOW sfi = {};
        if (SUCCEEDED(SHGetFileInfoW(L"", FILE_ATTRIBUTE_DRIVE, &sfi, sizeof(sfi),
                                     SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES))
            && sfi.hIcon) {
            img = hiconToQImage(sfi.hIcon);
            DestroyIcon(sfi.hIcon);
        }
        return img;
    }
    // 3. folder / folder-open / 其他：对真实可访问目录取图标
    const QString desktop = knownFolderPath(FOLDERID_Desktop);
    QImage img = shellIconForPath(desktop);
    if (!img.isNull()) return img;
    // 最终兜底：FILE_ATTRIBUTE_DIRECTORY
    SHFILEINFOW sfi = {};
    if (SUCCEEDED(SHGetFileInfoW(L"", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi),
                                 SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES))
        && sfi.hIcon) {
        img = hiconToQImage(sfi.hIcon);
        DestroyIcon(sfi.hIcon);
    }
    return img;
}

#else   // 非 Windows（macOS 在 SystemIconProvider_mac.mm 单独实现，
         // 这里仅作为 Linux 构建的兜底）

static QString wellKnownPath(const QString &kind)
{
    if (kind == QStringLiteral("home"))     return QDir::homePath();
    if (kind == QStringLiteral("desktop"))  return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (kind == QStringLiteral("download")) return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (kind == QStringLiteral("pictures")) return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (kind == QStringLiteral("documents")) return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (kind == QStringLiteral("movies"))   return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
        || kind == QStringLiteral("computer")) return QStringLiteral("/");
    return QString();
}

QImage nativeSystemIcon(const QString &kind)
{
    const QString p = wellKnownPath(kind);
    if (!p.isEmpty() && QFileInfo::exists(p)) {
        QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter pn(&img);
        pn.setRenderHint(QPainter::Antialiasing);
        pn.setPen(Qt::NoPen);
        pn.setBrush(QColor(0x8A, 0x99, 0xAE));
        pn.drawRoundedRect(3, 9, 26, 17, 3, 3);
        pn.setBrush(QColor(0xB2, 0xC3, 0xD8));
        pn.drawRoundedRect(3, 6, 12, 6, 2, 2);
        return img;
    }
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter pn(&img);
    pn.setRenderHint(QPainter::Antialiasing);
    pn.setPen(Qt::NoPen);
    pn.setBrush(QColor(0x8A, 0x99, 0xAE));
    pn.drawRoundedRect(3, 9, 26, 17, 3, 3);
    pn.setBrush(QColor(0xB2, 0xC3, 0xD8));
    pn.drawRoundedRect(3, 6, 12, 6, 2, 2);
    return img;
}

#endif

// v1.5.2：矢量兜底图标 —— 当 native icon 失败（或 Linux fallback）时，
// 用 QPainter 绘制与 macOS 风格一致的简约图标，
// 覆盖所有可能的 kind（之前只覆盖了 folder/folder-open）
static QImage paintFallbackIcon(const QString &kind)
{
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    const QColor body(0x3A, 0x7A, 0xC4);      // macOS 蓝色文件夹主色
    const QColor tab(0x5B, 0x93, 0xCF);        // tab 亮一点
    const QColor accent(0xFF, 0xA7, 0x26);     // 琥珀（星标色）
    const QColor gray(0x88, 0x92, 0xA4);

    if (kind == QStringLiteral("home")) {
        // 小房子：三角屋顶 + 方形主体
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x6B, 0xB3, 0x7B));   // 绿色（家居感）
        QPolygon roof; roof << QPoint(16, 2) << QPoint(4, 14) << QPoint(28, 14);
        p.drawPolygon(roof);
        p.setBrush(body);
        p.drawRoundedRect(5, 14, 22, 15, 2, 2);
        p.setBrush(QColor(0xFF, 0xA7, 0x26));
        p.drawRoundedRect(14, 19, 5, 10, 1, 1);  // 门
    } else if (kind == QStringLiteral("desktop")) {
        // 显示器
        p.setBrush(gray);
        p.drawRoundedRect(3, 5, 26, 17, 2, 2);
        p.setBrush(QColor(0x1E, 0x29, 0x3B));
        p.drawRoundedRect(5, 7, 22, 13, 1, 1);
        p.setBrush(gray);
        p.drawRect(13, 22, 6, 3);
        p.drawRect(9, 25, 14, 1);
    } else if (kind == QStringLiteral("download")) {
        // 文件夹 + 向下箭头
        p.setBrush(body);
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(tab);
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(Qt::white);
        QPolygon arrow; arrow << QPoint(16, 12) << QPoint(16, 21) << QPoint(20, 17);
        QPolygon arrow2; arrow2 << QPoint(16, 21) << QPoint(12, 17) << QPoint(16, 12);
        p.drawPolygon(arrow); p.drawPolygon(arrow2);
        p.drawRect(14, 14, 4, 7);
    } else if (kind == QStringLiteral("documents")) {
        // 叠起来的纸
        p.setBrush(QColor(0xE8, 0xEA, 0xEF));
        p.drawRoundedRect(5, 4, 20, 24, 2, 2);
        p.setBrush(QColor(0x3A, 0x7A, 0xC4));
        p.drawRect(8, 10, 14, 1);
        p.drawRect(8, 13, 14, 1);
        p.drawRect(8, 16, 10, 1);
    } else if (kind == QStringLiteral("pictures")) {
        // 山峰 + 太阳（极简）
        p.setBrush(body);
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(tab);
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(QColor(0x4A, 0xC7, 0x6B));
        p.drawRoundedRect(7, 14, 18, 10, 1, 1);
        p.setBrush(QColor(0x2E, 0x8B, 0x4C));
        QPolygon peak; peak << QPoint(9, 22) << QPoint(14, 16) << QPoint(19, 22);
        p.drawPolygon(peak);
        p.setBrush(accent);
        p.drawEllipse(20, 12, 4, 4);
    } else if (kind == QStringLiteral("movies")) {
        // 胶片
        p.setBrush(QColor(0x1A, 0x1A, 0x22));
        p.drawRoundedRect(3, 9, 26, 17, 3, 3);
        p.setBrush(QColor(0x1A, 0x1A, 0x22));
        p.drawRoundedRect(3, 6, 12, 6, 2, 2);
        p.setBrush(gray);
        for (int y = 11; y <= 22; y += 4) {
            for (int x = 5; x <= 25; x += 4) {
                p.drawRect(x, y, 2, 2);
            }
        }
    } else if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
               || kind == QStringLiteral("computer")) {
        // 硬盘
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
        // v1.5.2：native 取不到时先试 qrc 资源（folder/folder-open），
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
