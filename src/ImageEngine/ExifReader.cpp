#include "ExifReader.h"

#include <QDataStream>
#include <QFile>

namespace pixora {

QJsonObject ExifReader::Data::toJson() const
{
    QJsonObject o;
    if (!cameraMake.isEmpty()) o.insert(QStringLiteral("cameraMake"), cameraMake);
    if (!cameraModel.isEmpty()) o.insert(QStringLiteral("cameraModel"), cameraModel);
    if (!lensModel.isEmpty()) o.insert(QStringLiteral("lensModel"), lensModel);
    if (!focalLength.isEmpty()) o.insert(QStringLiteral("focalLength"), focalLength);
    if (!aperture.isEmpty()) o.insert(QStringLiteral("aperture"), aperture);
    if (!shutterSpeed.isEmpty()) o.insert(QStringLiteral("shutterSpeed"), shutterSpeed);
    if (iso > 0) o.insert(QStringLiteral("iso"), iso);
    if (captured.isValid()) o.insert(QStringLiteral("captured"), captured.toString(Qt::ISODate));
    if (hasGps) {
        o.insert(QStringLiteral("latitude"), latitude);
        o.insert(QStringLiteral("longitude"), longitude);
    }
    return o;
}

bool ExifReader::hasExiv2()
{
#ifdef PIXORA_HAS_EXIV2
    return true;
#else
    return false;
#endif
}

namespace {

// 从 JPEG 中提取 APP1 Exif 段（TIFF header + IFD0/ExifIFD），只读取需要的少量字段。
// 不依赖第三方库，缺失字段一律留空，不生成虚假信息。
// JPEG SOF：不解码像素也能拿到真实宽高。14/16 位精度 Qt 解码器不支持，
// 但头里的尺寸是有效的，EXIF 也能读——这正是「只显示 EXIF、没有文件信息」的根因。
QSize jpegSofSize(const QByteArray &data)
{
    if (data.size() < 4 || quint8(data[0]) != 0xFF || quint8(data[1]) != 0xD8) return QSize();
    int i = 2;
    while (i + 9 < data.size()) {
        if (quint8(data[i]) != 0xFF) { ++i; continue; }
        const quint8 marker = quint8(data[i + 1]);
        if (marker == 0xFF) { ++i; continue; }
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD9)) { i += 2; continue; }
        if (i + 4 > data.size()) break;
        const quint16 length = (quint8(data[i + 2]) << 8) | quint8(data[i + 3]);
        // SOF0/1/2/3/5/6/7/9/10/11/13/14/15（排除 DHT=C4 / JPG=C8 / DAC=CC）
        const bool sof = (marker >= 0xC0 && marker <= 0xCF)
                         && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
        if (sof && length >= 7 && i + 9 <= data.size()) {
            const int h = (quint8(data[i + 5]) << 8) | quint8(data[i + 6]);
            const int w = (quint8(data[i + 7]) << 8) | quint8(data[i + 8]);
            if (w > 0 && h > 0) return QSize(w, h);
            return QSize();
        }
        i += 2 + length;
    }
    return QSize();
}

// PNG IHDR：宽高固定在大端偏移 16/20，和解码器无关。
QSize pngIhdrSize(const QByteArray &head)
{
    static const QByteArray sig("\x89PNG\r\n\x1a\n", 8);
    if (!head.startsWith(sig) || head.size() < 24) return QSize();
    const auto be32 = [&head](int offset) {
        return int((quint8(head[offset]) << 24) | (quint8(head[offset + 1]) << 16)
                   | (quint8(head[offset + 2]) << 8) | quint8(head[offset + 3]));
    };
    const int w = be32(16), h = be32(20);
    return (w > 0 && h > 0) ? QSize(w, h) : QSize();
}

QByteArray extractJpegExif(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    const QByteArray head = file.read(2);
    if (head.size() < 2 || static_cast<quint8>(head[0]) != 0xFF || static_cast<quint8>(head[1]) != 0xD8)
        return QByteArray();

    while (!file.atEnd()) {
        const QByteArray markerHead = file.read(2);
        if (markerHead.size() < 2) break;
        const quint8 m0 = static_cast<quint8>(markerHead[0]);
        const quint8 m1 = static_cast<quint8>(markerHead[1]);
        if (m0 != 0xFF) break;
        if (m1 == 0xD9 || m1 == 0xDA) break;   // EOI / SOS：扫描数据开始
        if (m1 == 0xFF) continue;
        const QByteArray lenBytes = file.read(2);
        if (lenBytes.size() < 2) break;
        const quint16 length = static_cast<quint16>((static_cast<quint8>(lenBytes[0]) << 8) |
                                                     static_cast<quint8>(lenBytes[1]));
        if (length < 2) break;
        const QByteArray payload = file.read(length - 2);
        if (m1 == 0xE1 && payload.startsWith("Exif\0\0")) {
            return payload.mid(6);
        }
    }
    return QByteArray();
}

struct TiffReader {
    QByteArray data;
    bool little = true;

    explicit TiffReader(QByteArray d) : data(std::move(d)) {
        if (data.size() < 8) return;
        const QByteArray bo = data.mid(0, 2);
        little = (bo == "II");
    }

    quint16 u16(int offset) const {
        if (offset < 0 || offset + 2 > data.size()) return 0;
        const auto p = data.constData() + offset;
        return little ? (quint8(p[0]) | (quint8(p[1]) << 8))
                      : (quint8(p[0]) << 8 | quint8(p[1]));
    }
    quint32 u32(int offset) const {
        if (offset < 0 || offset + 4 > data.size()) return 0;
        const auto p = data.constData() + offset;
        if (little)
            return quint8(p[0]) | (quint8(p[1]) << 8) | (quint8(p[2]) << 16) | (quint8(p[3]) << 24);
        return (quint8(p[0]) << 24) | (quint8(p[1]) << 16) | (quint8(p[2]) << 8) | quint8(p[3]);
    }
    double rational(int offset) const {
        if (offset + 8 > data.size()) return 0.0;
        const quint32 num = u32(offset);
        const quint32 den = u32(offset + 4);
        return den == 0 ? 0.0 : double(num) / double(den);
    }

    // 读取 EXIF ASCII（type=2）字段。传入 IFD entry 的 value 字段绝对位置。
    // 注意两个坑（v1.4.4 后实测）：
    //  1) count<=4 时值内联存在 value 字段本身，必须直接取该地址；
    //     若无条件 t.u32(valueField) 会把前 4 个 ASCII 字节当偏移量（GPS N/S、E/W 全错）。
    //  2) ASCII 串以 NUL 结尾，QString::trimmed() 不去除 '\\0'，
    //     必须截断到首个 NUL，否则 UI 在品牌/型号后显示方块乱码。
    QString asciiValue(int valueField, quint32 count) const {
        const int n = int(qMin<quint32>(count, 200));
        if (n <= 0 || valueField < 0 || valueField + 4 > data.size()) return QString();
        const int valueOffset = (count <= 4) ? valueField : int(u32(valueField));
        if (valueOffset < 0 || valueOffset + n > data.size()) return QString();
        QByteArray raw(data.constData() + valueOffset, n);
        const int nul = raw.indexOf('\0');
        if (nul >= 0) raw.truncate(nul);
        return QString::fromUtf8(raw).trimmed();
    }

    // 读取数值型 tag（SHORT/LONG），count<=1 时值内联在 value 字段。
    int numericValue(int valueField, quint16 type) const {
        if (type == 3) return u16(valueField);
        if (type == 4) return int(u32(valueField));
        return 0;
    }

    // 遍历 IFD，回调 tag/type/count/valueFieldOffset（value 字段在 data 中的绝对位置）
    template <typename Fn>
    void visitIfd(quint32 ifdOffset, Fn fn) const {
        if (ifdOffset == 0 || ifdOffset + 2 > data.size()) return;
        const quint16 count = u16(int(ifdOffset));
        const int entrySize = 12;
        for (quint16 i = 0; i < count; ++i) {
            const int entry = int(ifdOffset) + 2 + i * entrySize;
            if (entry + entrySize > data.size()) break;
            const quint16 tag = u16(entry);
            const quint16 type = u16(entry + 2);
            const quint32 n = u32(entry + 4);
            fn(tag, type, n, entry + 8);
        }
    }
};

constexpr quint16 kTagMake = 0x010F;
constexpr quint16 kTagModel = 0x0110;
constexpr quint16 kTagDateTimeOriginal = 0x9003;
constexpr quint16 kTagExifIfdPointer = 0x8769;
constexpr quint16 kTagLensModel = 0xA434;
constexpr quint16 kTagFocalLength = 0x920A;
constexpr quint16 kTagFNumber = 0x829D;
constexpr quint16 kTagExposureTime = 0x829A;
constexpr quint16 kTagIso = 0x8827;
constexpr quint16 kTagGpsPointer = 0x8825;
constexpr quint16 kTagGpsLatitude = 0x0002;
constexpr quint16 kTagGpsLongitude = 0x0004;
constexpr quint16 kTagGpsLatRef = 0x0001;
constexpr quint16 kTagGpsLonRef = 0x0003;
constexpr quint16 kTagImageWidth = 0x0100;
constexpr quint16 kTagImageLength = 0x0101;
constexpr quint16 kTagOrientation = 0x0112;
constexpr quint16 kTagExifImageWidth = 0xA002;
constexpr quint16 kTagExifImageLength = 0xA003;

} // namespace

QSize ExifReader::pixelSize(const QString &filePath, int *orientation)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return QSize();
    // 4MB：覆盖 IFD0 / Exif 子 IFD / JPEG APP1，不解码整张图。
    const QByteArray head = file.read(4 * 1024 * 1024);
    file.close();
    if (head.size() < 8) return QSize();
    if (const QSize png = pngIhdrSize(head); png.isValid()) {
        if (orientation) *orientation = 1;
        return png;
    }

    QByteArray tiff;
    if (quint8(head[0]) == 0xFF && quint8(head[1]) == 0xD8)
        tiff = extractJpegExif(filePath);
    else if (head.startsWith("II") || head.startsWith("MM"))
        tiff = head;
    else {
        const int pos = head.indexOf("Exif\x00\x00");
        if (pos >= 0) tiff = head.mid(pos + 6);
    }

    int w = 0, h = 0, exifW = 0, exifH = 0, orient = 0;
    if (tiff.size() >= 8) {
        const TiffReader t(tiff);
        quint32 exifIfd = 0;
        t.visitIfd(t.u32(4), [&](quint16 tag, quint16 type, quint32, int valueField) {
            if (tag == kTagImageWidth) w = t.numericValue(valueField, type);
            if (tag == kTagImageLength) h = t.numericValue(valueField, type);
            if (tag == kTagOrientation) orient = t.numericValue(valueField, type);
            if (tag == kTagExifIfdPointer) exifIfd = t.u32(valueField);
        });
        if (exifIfd) {
            t.visitIfd(exifIfd, [&](quint16 tag, quint16 type, quint32, int valueField) {
                if (tag == kTagExifImageWidth) exifW = t.numericValue(valueField, type);
                if (tag == kTagExifImageLength) exifH = t.numericValue(valueField, type);
                if (tag == kTagOrientation && orient == 0) orient = t.numericValue(valueField, type);
            });
        }
    }
    // Exif 子 IFD 的宽高优先（IFD0 可能是缩略图尺寸）
    if (exifW > 0 && exifH > 0) { w = exifW; h = exifH; }
    if (w <= 0 || h <= 0) {
        const QSize sof = jpegSofSize(head);
        w = sof.width(); h = sof.height();
    }
    if (orientation) *orientation = (orient >= 1 && orient <= 8) ? orient : 1;
    if (w <= 0 || h <= 0) return QSize();
    if (orient >= 5 && orient <= 8) return QSize(h, w);   // 竖拍方向：交换显示宽高
    return QSize(w, h);
}

ExifReader::Data ExifReader::read(const QString &filePath)
{
    Data d;
    QByteArray tiff = extractJpegExif(filePath);
    if (tiff.size() < 8) {
        // TIFF 系 RAW（DNG/CR2/NEF/ARW）：文件本身即 TIFF 容器；
        // CR3 / RAF：EXIF 藏在前部的 "Exif\0\0" 块里。只读前 2MB 头信息。
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) return d;
        const QByteArray head = file.read(2 * 1024 * 1024);
        file.close();
        if (head.startsWith("II") || head.startsWith("MM")) {
            tiff = head;
        } else {
            const int pos = head.indexOf("Exif\x00\x00");
            if (pos >= 0) tiff = head.mid(pos + 6);
        }
    }
    if (tiff.size() < 8) return d;
    const TiffReader t(tiff);

    quint32 exifIfd = 0;
    quint32 gpsIfd = 0;

    // IFD0：相机品牌/型号 + 指向 ExifIFD 与 GPSIFD 的指针
    t.visitIfd(t.u32(4), [&](quint16 tag, quint16 type, quint32 count, int valueField) {
        if (tag == kTagMake && type == 2) d.cameraMake = t.asciiValue(valueField, count);
        if ((tag == kTagModel || tag == kTagLensModel) && type == 2) {
            const QString value = t.asciiValue(valueField, count);
            if (tag == kTagModel) d.cameraModel = value;
        }
        if (tag == kTagExifIfdPointer) exifIfd = t.u32(valueField);
        if (tag == kTagGpsPointer) gpsIfd = t.u32(valueField);
    });

    // ExifIFD：拍摄时间、镜头、焦距、光圈、快门、ISO
    if (exifIfd) {
        t.visitIfd(exifIfd, [&](quint16 tag, quint16 type, quint32 count, int valueField) {
            if (tag == kTagDateTimeOriginal && type == 2) {
                const QString s = t.asciiValue(valueField, count);
                d.captured = QDateTime::fromString(s, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
            }
            if (tag == kTagLensModel && type == 2) d.lensModel = t.asciiValue(valueField, count);
            if (tag == kTagFocalLength && type == 5)
                d.focalLength = QStringLiteral("%1 mm").arg(t.rational(t.u32(valueField)), 0, 'f', 1);
            if (tag == kTagFNumber && type == 5)
                d.aperture = QStringLiteral("f/%1").arg(t.rational(t.u32(valueField)), 0, 'f', 1);
            if (tag == kTagExposureTime && type == 5) {
                const double sec = t.rational(t.u32(valueField));
                if (sec > 0 && sec < 1)
                    d.shutterSpeed = QStringLiteral("1/%1 s").arg(qRound(1.0 / sec));
                else if (sec > 0)
                    d.shutterSpeed = QStringLiteral("%1 s").arg(sec, 0, 'f', 1);
            }
            if ((tag == kTagIso) && (type == 3 || type == 4))
                d.iso = type == 3 ? t.u16(valueField) : int(t.u32(valueField));
        });
    }

    // GPSIFD：纬度/经度 + 方向参考（N/S, E/W）
    if (gpsIfd) {
        double lat = 0.0, lon = 0.0;
        QString latRef, lonRef;
        t.visitIfd(gpsIfd, [&](quint16 tag, quint16 type, quint32 count, int valueField) {
            if (tag == kTagGpsLatRef && type == 2) latRef = t.asciiValue(valueField, count);
            if (tag == kTagGpsLonRef && type == 2) lonRef = t.asciiValue(valueField, count);
            if (tag == kTagGpsLatitude && type == 5 && count == 3) {
                const quint32 off = t.u32(valueField);
                lat = t.rational(off) + t.rational(off + 8) / 60.0 + t.rational(off + 16) / 3600.0;
                if (latRef == QLatin1String("S")) lat = -lat;
            }
            if (tag == kTagGpsLongitude && type == 5 && count == 3) {
                const quint32 off = t.u32(valueField);
                lon = t.rational(off) + t.rational(off + 8) / 60.0 + t.rational(off + 16) / 3600.0;
                if (lonRef == QLatin1String("W")) lon = -lon;
            }
        });
        // GPS 方向引用可能排在坐标之后，二次应用符号
        if (latRef == QLatin1String("S")) lat = -qAbs(lat);
        if (lonRef == QLatin1String("W")) lon = -qAbs(lon);
        if (lat != 0.0 || lon != 0.0) {
            d.hasGps = true;
            d.latitude = lat;
            d.longitude = lon;
        }
    }
    return d;
}

} // namespace pixora
