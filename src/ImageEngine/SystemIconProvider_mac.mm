// macOS 平台原生系统图标：NSWorkspace 真实图标
// （蓝色文件夹、带徽标的主目录/桌面/下载/图片/文稿/影片、磁盘、电脑）
#include <AppKit/AppKit.h>
#include <QDir>
#include <QStandardPaths>
#include <QImage>
#include <QString>

namespace pixora {

static QImage fromNSImage(NSImage *image)
{
    if (!image) return QImage();
    CGImageRef cg = [image CGImageForProposedRect:nil context:nil hints:nil];
    if (!cg) {
        // 非位图 backed 的 NSImage：经 TIFF 中转
        NSData *tiff = [image TIFFRepresentation];
        if (!tiff) return QImage();
        NSBitmapImageRep *rep = [[NSBitmapImageRep imageRepWithData:tiff] retain];
        cg = [rep CGImage];
        if (!cg) { [rep release]; return QImage(); }
        const size_t w = CGImageGetWidth(cg);
        const size_t h = CGImageGetHeight(cg);
        QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
        CGContextRef ctx = CGBitmapContextCreate(out.bits(), w, h, 8, out.bytesPerLine(),
                                                 CGColorSpaceCreateDeviceRGB(),
                                                 kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
        CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), cg);
        CGContextRelease(ctx);
        [rep release];
        return out;
    }
    const size_t w = CGImageGetWidth(cg);
    const size_t h = CGImageGetHeight(cg);
    QImage out(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
    CGContextRef ctx = CGBitmapContextCreate(out.bits(), w, h, 8, out.bytesPerLine(),
                                             CGColorSpaceCreateDeviceRGB(),
                                             kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), cg);
    CGContextRelease(ctx);
    return out;
}

static QString wellKnownPath(const QString &kind)
{
    if (kind == QStringLiteral("home")) return QDir::homePath();
    if (kind == QStringLiteral("desktop"))
        return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (kind == QStringLiteral("download"))
        return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (kind == QStringLiteral("pictures"))
        return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (kind == QStringLiteral("documents"))
        return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (kind == QStringLiteral("movies"))
        return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (kind == QStringLiteral("drive") || kind == QStringLiteral("volume")
        || kind == QStringLiteral("computer"))
        return QStringLiteral("/");
    return QString();   // folder / folder-open：任意已存在目录
}

QImage nativeSystemIcon(const QString &kind)
{
    @autoreleasepool {
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        const QString p = wellKnownPath(kind);
        NSString *path = nil;
        if (!p.isEmpty()) {
            path = p.toNSString();
        } else {
            // folder / folder-open：用 /Users 作为兜底 ——
            // 必定存在且可访问，iconForFile 返回标准蓝色文件夹；
            // 不依赖 /Applications（TCC 未授权时会返回 nil）
            path = @"/Users";
        }
        NSImage *icon = path ? [ws iconForFile:path] : nil;
        if (!icon) return QImage();
        return fromNSImage(icon);
    }
}

} // namespace pixora
