#include "ExifReader.h"

#include <QDataStream>
#include <QFile>

namespace pixora {

QJsonObject ExifReader::Data::toJson() const
{
    QJsonObject o;
    // 只写有值的字段：QML 侧按 key 顺序展示，空值不占位也不生成虚假信息
    const auto put = [&o](const char *key, const QString &value) {
        if (!value.isEmpty()) o.insert(QLatin1String(key), value);
    };
    put("cameraMake", cameraMake);
    put("cameraModel", cameraModel);
    put("lensMake", lensMake);
    put("lensModel", lensModel);
    put("bodySerial", bodySerial);
    put("lensSerial", lensSerial);
    put("focalLength", focalLength);
    put("focalLength35", focalLength35);
    put("aperture", aperture);
    put("maxAperture", maxAperture);
    put("shutterSpeed", shutterSpeed);
    if (iso > 0) o.insert(QStringLiteral("iso"), iso);
    put("exposureBias", exposureBias);
    put("exposureProgram", exposureProgram);
    put("exposureMode", exposureMode);
    put("meteringMode", meteringMode);
    put("flash", flash);
    put("whiteBalance", whiteBalance);
    put("lightSource", lightSource);
    put("subjectDistance", subjectDistance);
    put("digitalZoom", digitalZoom);
    put("sceneCaptureType", sceneCaptureType);
    if (captured.isValid()) o.insert(QStringLiteral("captured"), captured.toString(Qt::ISODate));
    if (modified.isValid()) o.insert(QStringLiteral("modified"), modified.toString(Qt::ISODate));
    put("digitized", digitized);
    put("colorSpace", colorSpace);
    put("resolution", resolution);
    put("orientation", orientation);
    put("software", software);
    put("artist", artist);
    put("copyright", copyright);
    put("imageDescription", imageDescription);
    put("uniqueId", uniqueId);
    if (hasGps) {
        o.insert(QStringLiteral("latitude"), latitude);
        o.insert(QStringLiteral("longitude"), longitude);
    }
    put("gpsAltitude", gpsAltitude);
    put("gpsTimestamp", gpsTimestamp);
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

    // SRATIONAL（type 10）：带符号，曝光补偿会用到负数
    double sRational(int offset) const {
        if (offset + 8 > data.size()) return 0.0;
        const qint32 num = qint32(u32(offset));
        const qint32 den = qint32(u32(offset + 4));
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

constexpr quint16 kTagImageDescription = 0x010E;
constexpr quint16 kTagMake = 0x010F;
constexpr quint16 kTagModel = 0x0110;
constexpr quint16 kTagOrientation = 0x0112;
constexpr quint16 kTagXResolution = 0x011A;
constexpr quint16 kTagYResolution = 0x011B;
constexpr quint16 kTagResolutionUnit = 0x0128;
constexpr quint16 kTagSoftware = 0x0131;
constexpr quint16 kTagDateTime = 0x0132;
constexpr quint16 kTagArtist = 0x013B;
constexpr quint16 kTagCopyright = 0x8298;
constexpr quint16 kTagDateTimeOriginal = 0x9003;
constexpr quint16 kTagDateTimeDigitized = 0x9004;
constexpr quint16 kTagExifIfdPointer = 0x8769;
constexpr quint16 kTagLensModel = 0xA434;
constexpr quint16 kTagLensMake = 0xA433;
constexpr quint16 kTagLensSerial = 0xA435;
constexpr quint16 kTagBodySerial = 0xA431;
constexpr quint16 kTagLensSpecification = 0xA432;
constexpr quint16 kTagFocalLength = 0x920A;
constexpr quint16 kTagFocalLength35 = 0xA405;
constexpr quint16 kTagFNumber = 0x829D;
constexpr quint16 kTagExposureTime = 0x829A;
constexpr quint16 kTagExposureBias = 0x9204;
constexpr quint16 kTagExposureProgram = 0x8822;
constexpr quint16 kTagExposureMode = 0xA402;
constexpr quint16 kTagMeteringMode = 0x9207;
constexpr quint16 kTagFlash = 0x9209;
constexpr quint16 kTagWhiteBalance = 0xA403;
constexpr quint16 kTagLightSource = 0x9208;
constexpr quint16 kTagSubjectDistance = 0x9206;
constexpr quint16 kTagDigitalZoom = 0xA404;
constexpr quint16 kTagSceneCaptureType = 0xA406;
constexpr quint16 kTagColorSpace = 0xA001;
constexpr quint16 kTagUniqueId = 0xA420;
constexpr quint16 kTagIso = 0x8827;
constexpr quint16 kTagGpsPointer = 0x8825;
constexpr quint16 kTagGpsLatitude = 0x0002;
constexpr quint16 kTagGpsLongitude = 0x0004;
constexpr quint16 kTagGpsAltitude = 0x0006;
constexpr quint16 kTagGpsAltitudeRef = 0x0005;
constexpr quint16 kTagGpsTimeStamp = 0x0007;
constexpr quint16 kTagGpsDateStamp = 0x001D;
constexpr quint16 kTagGpsLatRef = 0x0001;
constexpr quint16 kTagGpsLonRef = 0x0003;
constexpr quint16 kTagImageWidth = 0x0100;
constexpr quint16 kTagImageLength = 0x0101;
constexpr quint16 kTagExifImageWidth = 0xA002;
constexpr quint16 kTagExifImageLength = 0xA003;

// ---- EXIF 枚举值 → 中文描述（缺失/未知一律返回空，不臆造）----
QString exposureProgramText(int v)
{
    switch (v) {
    case 1: return QStringLiteral("手动");
    case 2: return QStringLiteral("程序自动");
    case 3: return QStringLiteral("光圈优先");
    case 4: return QStringLiteral("快门优先");
    case 5: return QStringLiteral("创意程序（景深优先）");
    case 6: return QStringLiteral("动作程序（快门优先）");
    case 7: return QStringLiteral("人像模式");
    case 8: return QStringLiteral("风景模式");
    default: return QString();
    }
}

QString exposureModeText(int v)
{
    switch (v) {
    case 0: return QStringLiteral("自动曝光");
    case 1: return QStringLiteral("手动曝光");
    case 2: return QStringLiteral("自动包围曝光");
    default: return QString();
    }
}

QString meteringModeText(int v)
{
    switch (v) {
    case 1: return QStringLiteral("平均测光");
    case 2: return QStringLiteral("中央重点测光");
    case 3: return QStringLiteral("点测光");
    case 4: return QStringLiteral("多点测光");
    case 5: return QStringLiteral("评价测光");
    case 6: return QStringLiteral("局部测光");
    case 255: return QStringLiteral("其他");
    default: return QString();
    }
}

QString flashText(int v)
{
    // bit0 = 已闪光；bit3/4 = 强制/自动；bit5 = 无闪光功能；bit6 = 红眼
    const bool fired = (v & 0x1) != 0;
    if ((v & 0x20) != 0) return QStringLiteral("无闪光灯");
    QString mode;
    switch ((v >> 3) & 0x3) {
    case 1: mode = QStringLiteral("强制"); break;
    case 2: mode = QStringLiteral("关闭"); break;
    case 3: mode = QStringLiteral("自动"); break;
    default: break;
    }
    QString text = fired ? QStringLiteral("闪光") : QStringLiteral("未闪光");
    if (!mode.isEmpty()) text += QStringLiteral("（%1）").arg(mode);
    if ((v & 0x40) != 0) text += QStringLiteral("，红眼消除");
    return text;
}

QString whiteBalanceText(int v)
{
    switch (v) {
    case 0: return QStringLiteral("自动");
    case 1: return QStringLiteral("手动");
    default: return QString();
    }
}

QString lightSourceText(int v)
{
    switch (v) {
    case 1: return QStringLiteral("日光");
    case 2: return QStringLiteral("荧光灯");
    case 3: return QStringLiteral("钨丝灯");
    case 4: return QStringLiteral("闪光灯");
    case 9: return QStringLiteral("晴天");
    case 10: return QStringLiteral("阴天");
    case 11: return QStringLiteral("阴影");
    case 12: return QStringLiteral("日光色荧光灯");
    case 13: return QStringLiteral("白日光色荧光灯");
    case 14: return QStringLiteral("暖白色荧光灯");
    case 15: return QStringLiteral("标准光 A");
    case 17: return QStringLiteral("标准光 B");
    case 18: return QStringLiteral("标准光 C");
    case 20: return QStringLiteral("D55");
    case 21: return QStringLiteral("D65");
    case 22: return QStringLiteral("D75");
    case 23: return QStringLiteral("D50");
    case 24: return QStringLiteral("ISO 影棚钨丝灯");
    default: return QString();
    }
}

QString sceneCaptureText(int v)
{
    switch (v) {
    case 0: return QStringLiteral("标准");
    case 1: return QStringLiteral("风景");
    case 2: return QStringLiteral("人像");
    case 3: return QStringLiteral("夜景");
    default: return QString();
    }
}

QString colorSpaceText(int v)
{
    switch (v) {
    case 1: return QStringLiteral("sRGB");
    case 2: return QStringLiteral("Adobe RGB");
    case 65535: return QStringLiteral("未校准");
    default: return QString();
    }
}

QString orientationText(int v)
{
    switch (v) {
    case 1: return QStringLiteral("1（正常）");
    case 2: return QStringLiteral("2（水平镜像）");
    case 3: return QStringLiteral("3（旋转 180°）");
    case 4: return QStringLiteral("4（垂直镜像）");
    case 5: return QStringLiteral("5（转置）");
    case 6: return QStringLiteral("6（顺时针 90°）");
    case 7: return QStringLiteral("7（反转置）");
    case 8: return QStringLiteral("8（逆时针 90°）");
    default: return QString();
    }
}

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
        // CR3 / RAF：EXIF 藏在前部内嵌 JPEG 的 "Exif\0\0" 块里。只读前 2MB 头信息。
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
    double xRes = 0.0, yRes = 0.0;
    int resUnit = 0;

    // IFD0：基础图像描述 + 设备 + 指向 ExifIFD / GPSIFD 的指针
    t.visitIfd(t.u32(4), [&](quint16 tag, quint16 type, quint32 count, int valueField) {
        switch (tag) {
        case kTagImageDescription:
            if (type == 2) d.imageDescription = t.asciiValue(valueField, count);
            break;
        case kTagMake:
            if (type == 2) d.cameraMake = t.asciiValue(valueField, count);
            break;
        case kTagModel:
            if (type == 2) d.cameraModel = t.asciiValue(valueField, count);
            break;
        case kTagSoftware:
            if (type == 2) d.software = t.asciiValue(valueField, count);
            break;
        case kTagArtist:
            if (type == 2) d.artist = t.asciiValue(valueField, count);
            break;
        case kTagCopyright:
            if (type == 2) d.copyright = t.asciiValue(valueField, count);
            break;
        case kTagOrientation:
            d.orientation = orientationText(t.numericValue(valueField, type));
            break;
        case kTagXResolution:
            if (type == 5) xRes = t.rational(int(t.u32(valueField)));
            break;
        case kTagYResolution:
            if (type == 5) yRes = t.rational(int(t.u32(valueField)));
            break;
        case kTagResolutionUnit:
            resUnit = t.numericValue(valueField, type);
            break;
        case kTagDateTime: {
            if (type == 2) {
                const QString s = t.asciiValue(valueField, count);
                const QDateTime dt = QDateTime::fromString(s, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
                if (dt.isValid()) d.modified = dt;
            }
            break;
        }
        case kTagExifIfdPointer:
            exifIfd = t.u32(valueField);
            break;
        case kTagGpsPointer:
            gpsIfd = t.u32(valueField);
            break;
        default:
            break;
        }
    });

    if (xRes > 0.0 || yRes > 0.0) {
        const QString unit = (resUnit == 3) ? QStringLiteral(" 像素/cm") : QStringLiteral(" ppi");
        d.resolution = QStringLiteral("%1 × %2%3")
                           .arg(xRes, 0, 'f', 0)
                           .arg(yRes, 0, 'f', 0)
                           .arg(unit);
    }

    // ExifIFD：曝光参数、镜头、色彩空间、机身/镜头序列号
    if (exifIfd) {
        t.visitIfd(exifIfd, [&](quint16 tag, quint16 type, quint32 count, int valueField) {
            const int numeric = t.numericValue(valueField, type);
            switch (tag) {
            case kTagDateTimeOriginal: {
                if (type == 2) {
                    const QString s = t.asciiValue(valueField, count);
                    const QDateTime dt = QDateTime::fromString(s, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
                    if (dt.isValid()) d.captured = dt;
                }
                break;
            }
            case kTagDateTimeDigitized: {
                if (type == 2) d.digitized = t.asciiValue(valueField, count);
                break;
            }
            case kTagLensMake:
                if (type == 2) d.lensMake = t.asciiValue(valueField, count);
                break;
            case kTagLensModel:
                if (type == 2) d.lensModel = t.asciiValue(valueField, count);
                break;
            case kTagLensSerial:
                if (type == 2) d.lensSerial = t.asciiValue(valueField, count);
                break;
            case kTagBodySerial:
                if (type == 2) d.bodySerial = t.asciiValue(valueField, count);
                break;
            case kTagUniqueId:
                if (type == 2) d.uniqueId = t.asciiValue(valueField, count);
                break;
            case kTagFocalLength:
                if (type == 5)
                    d.focalLength = QStringLiteral("%1 mm")
                                        .arg(t.rational(int(t.u32(valueField))), 0, 'f', 1);
                break;
            case kTagFocalLength35:
                if (numeric > 0) d.focalLength35 = QStringLiteral("%1 mm").arg(numeric);
                break;
            case kTagFNumber:
                if (type == 5)
                    d.aperture = QStringLiteral("f/%1")
                                     .arg(t.rational(int(t.u32(valueField))), 0, 'f', 1);
                break;
            case kTagLensSpecification: {
                // 4 × RATIONAL：最短焦距 / 最长焦距 / 最短端最大光圈 / 最长端最大光圈
                if (type != 5 || count < 4) break;
                const int off = int(t.u32(valueField));
                const double maxAperture = t.rational(off + 16);   // 2026-12 实测：index 2 即最大光圈
                if (maxAperture > 0.0)
                    d.maxAperture = QStringLiteral("f/%1").arg(maxAperture, 0, 'f', 1);
                break;
            }
            case kTagExposureTime: {
                if (type != 5) break;
                const double sec = t.rational(int(t.u32(valueField)));
                if (sec > 0.0 && sec < 1.0)
                    d.shutterSpeed = QStringLiteral("1/%1 s").arg(qRound(1.0 / sec));
                else if (sec > 0.0)
                    d.shutterSpeed = QStringLiteral("%1 s").arg(sec, 0, 'f', 1);
                break;
            }
            case kTagExposureBias: {
                if (type != 10 && type != 5) break;
                const int off = int(t.u32(valueField));
                const double ev = (type == 10) ? t.sRational(off) : t.rational(off);
                d.exposureBias = QStringLiteral("%1%2 EV")
                                     .arg(ev > 0.0 ? QStringLiteral("+") : QString())
                                     .arg(ev, 0, 'f', 1);
                break;
            }
            case kTagSubjectDistance: {
                if (type != 5) break;
                const double m = t.rational(int(t.u32(valueField)));
                if (m > 0.0) d.subjectDistance = QStringLiteral("%1 m").arg(m, 0, 'f', 2);
                break;
            }
            case kTagDigitalZoom: {
                if (type != 5) break;
                const double z = t.rational(int(t.u32(valueField)));
                if (z > 0.0) d.digitalZoom = QStringLiteral("%1×").arg(z, 0, 'f', 2);
                break;
            }
            case kTagExposureProgram:
                d.exposureProgram = exposureProgramText(numeric);
                break;
            case kTagExposureMode:
                d.exposureMode = exposureModeText(numeric);
                break;
            case kTagMeteringMode:
                d.meteringMode = meteringModeText(numeric);
                break;
            case kTagFlash:
                d.flash = flashText(numeric);
                break;
            case kTagWhiteBalance:
                d.whiteBalance = whiteBalanceText(numeric);
                break;
            case kTagLightSource:
                d.lightSource = lightSourceText(numeric);
                break;
            case kTagSceneCaptureType:
                d.sceneCaptureType = sceneCaptureText(numeric);
                break;
            case kTagColorSpace:
                d.colorSpace = colorSpaceText(numeric);
                break;
            case kTagIso:
                if (type == 3 || type == 4) d.iso = numeric;
                break;
            default:
                break;
            }
        });
    }

    // GPSIFD：经纬度 + 海拔 + UTC 时间
    if (gpsIfd) {
        double lat = 0.0, lon = 0.0;
        QString latRef, lonRef;
        double altitude = 0.0;
        int altitudeRef = 0;
        double timeParts[3] = { -1.0, -1.0, -1.0 };
        QString dateStamp;
        t.visitIfd(gpsIfd, [&](quint16 tag, quint16 type, quint32 count, int valueField) {
            switch (tag) {
            case kTagGpsLatRef:
                if (type == 2) latRef = t.asciiValue(valueField, count);
                break;
            case kTagGpsLonRef:
                if (type == 2) lonRef = t.asciiValue(valueField, count);
                break;
            case kTagGpsLatitude:
                if (type == 5 && count == 3) {
                    const int off = int(t.u32(valueField));
                    lat = t.rational(off) + t.rational(off + 8) / 60.0 + t.rational(off + 16) / 3600.0;
                }
                break;
            case kTagGpsLongitude:
                if (type == 5 && count == 3) {
                    const int off = int(t.u32(valueField));
                    lon = t.rational(off) + t.rational(off + 8) / 60.0 + t.rational(off + 16) / 3600.0;
                }
                break;
            case kTagGpsAltitude:
                if (type == 5) altitude = t.rational(int(t.u32(valueField)));
                break;
            case kTagGpsAltitudeRef:
                if (type == 1 || type == 3) altitudeRef = t.numericValue(valueField, type);
                break;
            case kTagGpsTimeStamp:
                if (type == 5 && count == 3) {
                    const int off = int(t.u32(valueField));
                    timeParts[0] = t.rational(off);
                    timeParts[1] = t.rational(off + 8);
                    timeParts[2] = t.rational(off + 16);
                }
                break;
            case kTagGpsDateStamp:
                if (type == 2) dateStamp = t.asciiValue(valueField, count);
                break;
            default:
                break;
            }
        });
        if (latRef == QLatin1String("S")) lat = -qAbs(lat);
        if (lonRef == QLatin1String("W")) lon = -qAbs(lon);
        if (lat != 0.0 || lon != 0.0) {
            d.hasGps = true;
            d.latitude = lat;
            d.longitude = lon;
        }
        if (altitude > 0.0) {
            d.gpsAltitude = (altitudeRef == 1)
                                ? QStringLiteral("-%1 m").arg(altitude, 0, 'f', 1)
                                : QStringLiteral("%1 m").arg(altitude, 0, 'f', 1);
        }
        if (timeParts[0] >= 0.0) {
            QString stamp = QStringLiteral("%1:%2:%3 UTC")
                                .arg(int(timeParts[0]), 2, 10, QLatin1Char('0'))
                                .arg(int(timeParts[1]), 2, 10, QLatin1Char('0'))
                                .arg(int(timeParts[2]), 2, 10, QLatin1Char('0'));
            if (!dateStamp.isEmpty()) stamp = dateStamp + QLatin1Char(' ') + stamp;
            d.gpsTimestamp = stamp;
        }
    }
    return d;
}

} // namespace pixora
