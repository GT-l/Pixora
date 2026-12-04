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

} // namespace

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
