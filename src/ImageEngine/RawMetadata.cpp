#include "RawMetadata.h"

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QTransform>

namespace pixora {

namespace {

constexpr quint16 kTagImageWidth = 0x0100;
constexpr quint16 kTagImageLength = 0x0101;
constexpr quint16 kTagOrientation = 0x0112;
constexpr quint16 kTagExifIfdPointer = 0x8769;

quint16 readU16(const QByteArray &data, int offset, bool little)
{
    if (offset < 0 || offset + 2 > data.size()) return 0;
    const auto *p = data.constData() + offset;
    return little ? static_cast<quint16>(quint8(p[0]) | (quint8(p[1]) << 8))
                  : static_cast<quint16>((quint8(p[0]) << 8) | quint8(p[1]));
}

quint32 readU32(const QByteArray &data, int offset, bool little)
{
    if (offset < 0 || offset + 4 > data.size()) return 0;
    const auto *p = data.constData() + offset;
    if (little)
        return quint8(p[0]) | (quint8(p[1]) << 8) | (quint8(p[2]) << 16) | (quint8(p[3]) << 24);
    return (quint8(p[0]) << 24) | (quint8(p[1]) << 16) | (quint8(p[2]) << 8) | quint8(p[3]);
}

bool looksLikeTiff(const QByteArray &data)
{
    if (data.startsWith("II") || data.startsWith("MM")) {
        const quint16 magic = readU16(data, 2, data.startsWith("II"));
        return magic == 42;
    }
    return false;
}

// 在一段 TIFF 数据（文件本体或 Exif 块内容）里解析 IFD0 的方向与宽高。
struct TiffQuick {
    int orientation = 0;    // 0 = 未找到
    int width = 0;
    int height = 0;
};

// 解析单个 IFD 的方向标签（宽高只在 IFD0 有意义，由调用方限制）
int parseIfdOrientation(const QByteArray &data, quint32 ifdOffset, bool little)
{
    if (int(ifdOffset) + 2 > data.size()) return 0;
    const quint16 count = readU16(data, int(ifdOffset), little);
    for (quint16 i = 0; i < count; ++i) {
        const int entry = int(ifdOffset) + 2 + i * 12;
        if (entry + 12 > data.size()) break;
        if (readU16(data, entry, little) == kTagOrientation) {
            if (readU16(data, entry + 2, little) == 3) {
                const int v = readU16(data, entry + 8, little);
                if (v >= 1 && v <= 8) return v;
            }
        }
    }
    return 0;
}

TiffQuick parseTiffIfd0(const QByteArray &data)
{
    TiffQuick out;
    if (!looksLikeTiff(data)) return out;
    const bool little = data.startsWith("II");
    const quint32 ifd0 = readU32(data, 4, little);
    if (ifd0 == 0 || int(ifd0) + 2 > data.size()) return out;
    const quint16 count = readU16(data, int(ifd0), little);
    quint32 exifIfdOffset = 0;
    for (quint16 i = 0; i < count; ++i) {
        const int entry = int(ifd0) + 2 + i * 12;
        if (entry + 12 > data.size()) break;
        const quint16 tag = readU16(data, entry, little);
        const int valueField = entry + 8;
        if (tag == kTagOrientation) {
            const quint16 type = readU16(data, entry + 2, little);
            if (type == 3) out.orientation = readU16(data, valueField, little);
        } else if (tag == kTagImageWidth) {
            const quint16 type = readU16(data, entry + 2, little);
            out.width = (type == 3) ? readU16(data, valueField, little)
                                    : int(readU32(data, valueField, little));
        } else if (tag == kTagImageLength) {
            const quint16 type = readU16(data, entry + 2, little);
            out.height = (type == 3) ? readU16(data, valueField, little)
                                     : int(readU32(data, valueField, little));
        } else if (tag == kTagExifIfdPointer) {
            exifIfdOffset = readU32(data, valueField, little);
        }
    }
    // 回退：部分机型（ARW/NEF 等）把 Orientation 放在 Exif 子 IFD
    if (out.orientation == 0 && exifIfdOffset != 0)
        out.orientation = parseIfdOrientation(data, exifIfdOffset, little);
    return out;
}

// 在文件前部搜索 "Exif\0\0"（CR3 / 部分容器把 TIFF 藏在 box 里）
QByteArray findEmbeddedExifTiff(const QByteArray &head)
{
    static const QByteArray marker("Exif\0\0");
    const int pos = head.indexOf(marker);
    if (pos < 0) return QByteArray();
    return head.mid(pos + marker.size());
}

// 在一段字节里找第一个完整 JPEG（SOI..EOI），用于 DNG/RAF 尺寸兜底
QByteArray findFirstJpeg(const QByteArray &data)
{
    const int soi = data.indexOf("\xFF\xD8\xFF");
    if (soi < 0) return QByteArray();
    const int eoi = data.indexOf("\xFF\xD9", soi + 3);
    if (eoi < 0) return QByteArray();
    return data.mid(soi, eoi - soi + 2);
}

// 从 JPEG 字节流里解析 SOF0/SOF2 拿宽高（不解码像素）
QSize parseJpegSof(const QByteArray &jpeg)
{
    if (jpeg.size() < 4) return QSize();
    int i = 2;
    while (i + 8 < jpeg.size()) {
        if (quint8(jpeg[i]) != 0xFF) { ++i; continue; }
        const quint8 marker = quint8(jpeg[i + 1]);
        if (marker == 0xFF) { ++i; continue; }
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD9)) { i += 2; continue; }
        if (i + 4 > jpeg.size()) break;
        const quint16 length = (quint8(jpeg[i + 2]) << 8) | quint8(jpeg[i + 3]);
        if ((marker == 0xC0 || marker == 0xC1 || marker == 0xC2) && length >= 7) {
            if (i + 9 <= jpeg.size()) {
                const int h = (quint8(jpeg[i + 5]) << 8) | quint8(jpeg[i + 6]);
                const int w = (quint8(jpeg[i + 7]) << 8) | quint8(jpeg[i + 8]);
                if (w > 0 && h > 0) return QSize(w, h);
            }
            return QSize();
        }
        i += 2 + length;
    }
    return QSize();
}

} // namespace

bool RawMetadata::isRawSuffix(const QString &suffix)
{
    static const QStringList rawSuffixes = {
        QStringLiteral("dng"), QStringLiteral("cr2"), QStringLiteral("cr3"),
        QStringLiteral("nef"), QStringLiteral("arw"), QStringLiteral("raf"),
        QStringLiteral("orf"), QStringLiteral("rw2"), QStringLiteral("crw"),
        QStringLiteral("nrw"), QStringLiteral("pef"), QStringLiteral("srw")
    };
    return rawSuffixes.contains(suffix.toLower());
}

RawMetadata::QuickInfo RawMetadata::quickInfo(const QString &path)
{
    QuickInfo info;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return info;
    // 2MB 通常足够覆盖 IFD0 与 Exif 块头部
    const QByteArray head = file.read(2 * 1024 * 1024);
    file.close();

    if (looksLikeTiff(head)) {
        const TiffQuick t = parseTiffIfd0(head);
        if (t.orientation >= 1 && t.orientation <= 8) info.orientation = t.orientation;
        if (t.width > 0 && t.height > 0) info.pixelSize = QSize(t.width, t.height);
        if (info.pixelSize.isValid()) return info;
        // 少数 DNG 把真实尺寸放在内嵌 JPEG：取第一段 JPEG 的 SOF 兜底
        const QByteArray jpeg = findFirstJpeg(head);
        if (!jpeg.isEmpty()) info.pixelSize = parseJpegSof(jpeg);
        return info;
    }

    // CR3 / RAF：找 Exif 块
    const QByteArray exifTiff = findEmbeddedExifTiff(head);
    if (!exifTiff.isEmpty()) {
        const TiffQuick t = parseTiffIfd0(exifTiff);
        if (t.orientation >= 1 && t.orientation <= 8) info.orientation = t.orientation;
        if (t.width > 0 && t.height > 0) info.pixelSize = QSize(t.width, t.height);
    }
    if (!info.pixelSize.isValid()) {
        const QByteArray jpeg = findFirstJpeg(head);
        if (!jpeg.isEmpty()) info.pixelSize = parseJpegSof(jpeg);
    }
    return info;
}

int RawMetadata::orientation(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return 1;
    const QByteArray head = file.read(4 * 1024 * 1024);
    file.close();

    QByteArray tiff;
    if (looksLikeTiff(head)) {
        tiff = head;
    } else {
        tiff = findEmbeddedExifTiff(head);
    }
    if (tiff.isEmpty()) return 1;
    const TiffQuick t = parseTiffIfd0(tiff);
    return (t.orientation >= 1 && t.orientation <= 8) ? t.orientation : 1;
}

bool RawMetadata::orientationSwapsDimensions(int orientation)
{
    return orientation >= 5 && orientation <= 8;
}

QImage RawMetadata::applyOrientation(const QImage &image, int orientation)
{
    if (image.isNull()) return image;
    QImage result = image;
    switch (orientation) {
    case 2: result = result.mirrored(true, false); break;              // 水平镜像
    case 3: result = result.mirrored(true, true); break;               // 旋转 180°
    case 4: result = result.mirrored(false, true); break;              // 垂直镜像
    case 5: result = result.mirrored(false, true)
                     .transformed(QTransform().rotate(90.0)); break;   // 转置
    case 6: result = result.transformed(QTransform().rotate(90.0)); break;  // 顺时针 90°
    case 7: result = result.mirrored(true, false)
                     .transformed(QTransform().rotate(90.0)); break;   // 反转置
    case 8: result = result.transformed(QTransform().rotate(270.0)); break; // 逆时针 90°
    default: break;
    }
    return result;
}

} // namespace pixora
