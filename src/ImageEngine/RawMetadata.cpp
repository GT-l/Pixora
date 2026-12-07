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
constexpr quint16 kTagExifImageWidth = 0xA002;   // ExifImageWidth
constexpr quint16 kTagExifImageLength = 0xA003;  // ExifImageLength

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

// 判断一段字节是不是「TIFF 结构的 RAW 容器」。
// 标准 TIFF magic 是 42，但厂商 RAW 各有私有 magic：
//   - 奥林巴斯 ORF：字节序标记后是 "RO"（小端文件写 "IIRO"，大端文件写 "MMOR"）
//   - 松下 RW2：字节序标记后是 "U\0"（小端文件写 "IIU\0"，大端文件写 "MM\0U"）
// 注意这些标记本身是对称的，按各自字节序读出来是同一个数值，
// 所以判定与 little 无关。只认 42 会让 ORF/RW2 整个落到「非 TIFF」分支，
// 尺寸与方向全部拿不到（v1.5.0 修复）。
bool looksLikeTiff(const QByteArray &data)
{
    if (!(data.startsWith("II") || data.startsWith("MM"))) return false;
    const quint16 magic = readU16(data, 2, data.startsWith("II"));
    return magic == 42       // 标准 TIFF / DNG / NEF / ARW / CR2
        || magic == 0x4F52   // ORF（"RO" / "OR"）
        || magic == 0x0055;  // RW2（"U\0" / "\0U"）
}

// 在一段 TIFF 数据（文件本体或 Exif 块内容）里解析 IFD0 的方向与宽高。
struct TiffQuick {
    int orientation = 0;    // 0 = 未找到
    int width = 0;
    int height = 0;
    int exifWidth = 0;      // Exif 子 IFD 的 ExifImageWidth/Length（部分机型只在 Exif 里写真实尺寸）
    int exifHeight = 0;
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

// 解析 Exif 子 IFD 的 ExifImageWidth(0xA002) / ExifImageLength(0xA003)
void parseIfdExifSize(const QByteArray &data, quint32 ifdOffset, bool little, TiffQuick &out)
{
    if (ifdOffset == 0 || int(ifdOffset) + 2 > data.size()) return;
    const quint16 count = readU16(data, int(ifdOffset), little);
    for (quint16 i = 0; i < count; ++i) {
        const int entry = int(ifdOffset) + 2 + i * 12;
        if (entry + 12 > data.size()) break;
        const quint16 tag = readU16(data, entry, little);
        if (tag != kTagExifImageWidth && tag != kTagExifImageLength) continue;
        const quint16 type = readU16(data, entry + 2, little);
        const int value = (type == 3) ? readU16(data, entry + 8, little)
                                      : int(readU32(data, entry + 8, little));
        if (value <= 0) continue;
        if (tag == kTagExifImageWidth) out.exifWidth = value;
        else out.exifHeight = value;
    }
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
    if (exifIfdOffset != 0) parseIfdExifSize(data, exifIfdOffset, little, out);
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
    // 4MB 足够覆盖 IFD0、Exif 块与绝大多数机型的内嵌预览 JPEG 头部
    // （2MB 时部分 ORF 的预览 JPEG 落在读取范围之外，SOF 兜底会失效）
    const QByteArray head = file.read(4 * 1024 * 1024);
    file.close();

    // 尺寸优先级：IFD0 → Exif 子 IFD → 内嵌 JPEG SOF。
    // IFD0 的 ImageWidth/Length 在部分机型（含奥林巴斯）里描述的是缩略图，
    // 小于 1000 像素时不能当作照片真实尺寸，必须继续往后找。
    const auto betterThan = [](int w, int h, int cw, int ch) {
        if (w <= 0 || h <= 0) return false;
        if (cw <= 0 || ch <= 0) return true;
        return qMax(w, h) > qMax(cw, ch);
    };

    if (looksLikeTiff(head)) {
        const TiffQuick t = parseTiffIfd0(head);
        if (t.orientation >= 1 && t.orientation <= 8) info.orientation = t.orientation;
        int w = t.width;
        int h = t.height;
        if (betterThan(t.exifWidth, t.exifHeight, w, h)) { w = t.exifWidth; h = t.exifHeight; }
        if (betterThan(w, h, info.pixelSize.width(), info.pixelSize.height()))
            info.pixelSize = QSize(w, h);
        if (info.pixelSize.isValid() && qMax(info.pixelSize.width(), info.pixelSize.height()) >= 1000)
            return info;
        // 少数 RAW（含 DNG / 部分 ORF）把真实尺寸放在内嵌 JPEG：取第一段 JPEG 的 SOF 兜底
        const QByteArray jpeg = findFirstJpeg(head);
        if (!jpeg.isEmpty()) {
            const QSize sof = parseJpegSof(jpeg);
            if (betterThan(sof.width(), sof.height(), info.pixelSize.width(), info.pixelSize.height()))
                info.pixelSize = sof;
        }
        return info;
    }

    // CR3 / RAF：找 Exif 块
    const QByteArray exifTiff = findEmbeddedExifTiff(head);
    if (!exifTiff.isEmpty()) {
        const TiffQuick t = parseTiffIfd0(exifTiff);
        if (t.orientation >= 1 && t.orientation <= 8) info.orientation = t.orientation;
        int w = t.width;
        int h = t.height;
        if (betterThan(t.exifWidth, t.exifHeight, w, h)) { w = t.exifWidth; h = t.exifHeight; }
        if (betterThan(w, h, info.pixelSize.width(), info.pixelSize.height()))
            info.pixelSize = QSize(w, h);
    }
    if (!info.pixelSize.isValid() || qMax(info.pixelSize.width(), info.pixelSize.height()) < 1000) {
        const QByteArray jpeg = findFirstJpeg(head);
        if (!jpeg.isEmpty()) {
            const QSize sof = parseJpegSof(jpeg);
            if (betterThan(sof.width(), sof.height(), info.pixelSize.width(), info.pixelSize.height()))
                info.pixelSize = sof;
        }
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
