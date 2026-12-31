#include "XmpMetadata.h"
#include "PhotoFormats.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace pixora {
namespace XmpMetadata {
namespace {

const char kXmpNs[] = "http://ns.adobe.com/xap/1.0/";
const char kPixoraNs[] = "https://github.com/GT-l/Pixora/xmp/1.0/";
const char kRdfNs[] = "http://www.w3.org/1999/02/22-rdf-syntax-ns#";
const char kItxtKeyword[] = "XML:com.adobe.xmp";

QByteArray readAllBytes(const QString &path, qint64 limit = -1)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return limit > 0 ? f.read(limit) : f.readAll();
}

QString labelNameForXmp(ColorLabel label)
{
    switch (label) {
    case ColorLabel::Red:    return QStringLiteral("Red");
    case ColorLabel::Orange: return QStringLiteral("Orange");
    case ColorLabel::Yellow: return QStringLiteral("Yellow");
    case ColorLabel::Green:  return QStringLiteral("Green");
    case ColorLabel::Blue:   return QStringLiteral("Blue");
    case ColorLabel::Purple: return QStringLiteral("Purple");
    case ColorLabel::None:
    default:                 return QString();
    }
}

ColorLabel labelFromXmp(const QString &name)
{
    const QString n = name.trimmed();
    if (n.compare(QStringLiteral("Red"), Qt::CaseInsensitive) == 0) return ColorLabel::Red;
    if (n.compare(QStringLiteral("Orange"), Qt::CaseInsensitive) == 0) return ColorLabel::Orange;
    if (n.compare(QStringLiteral("Yellow"), Qt::CaseInsensitive) == 0) return ColorLabel::Yellow;
    if (n.compare(QStringLiteral("Green"), Qt::CaseInsensitive) == 0) return ColorLabel::Green;
    if (n.compare(QStringLiteral("Blue"), Qt::CaseInsensitive) == 0) return ColorLabel::Blue;
    if (n.compare(QStringLiteral("Purple"), Qt::CaseInsensitive) == 0) return ColorLabel::Purple;
    return ColorLabel::None;
}

QString attrValue(const QString &packet, const QString &name)
{
    const QRegularExpression re(name + QStringLiteral("\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')"));
    const auto m = re.match(packet);
    if (!m.hasMatch()) return QString();
    return m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
}

void removeAttr(QString &packet, const QString &name)
{
    const QRegularExpression re(QStringLiteral("\\s+") + name + QStringLiteral("\\s*=\\s*(?:\"[^\"]*\"|'[^']*')"));
    packet.remove(re);
}

// 在 rdf:Description 起始标签上写入属性；必要时补命名空间声明。
void upsertDescriptionAttrs(QString &packet, const QStringList &attrs)
{
    const QRegularExpression re(QStringLiteral("<rdf:Description\\b[^>]*>"),
                                QRegularExpression::DotMatchesEverythingOption);
    const auto m = re.match(packet);
    if (!m.hasMatch()) return;

    QString tag = m.captured(0);
    const bool selfClosing = tag.endsWith(QStringLiteral("/>"));
    tag.chop(selfClosing ? 2 : 1);

    if (!tag.contains(QStringLiteral("xmlns:xmp=")))
        tag += QStringLiteral(" xmlns:xmp=\"%1\"").arg(QString::fromLatin1(kXmpNs));
    if (!tag.contains(QStringLiteral("xmlns:pixora=")))
        tag += QStringLiteral(" xmlns:pixora=\"%1\"").arg(QString::fromLatin1(kPixoraNs));
    for (const QString &attr : attrs) tag += QLatin1Char(' ') + attr;

    tag += selfClosing ? QStringLiteral("/>") : QStringLiteral(">");
    packet.replace(m.capturedStart(0), m.capturedLength(0), tag);
}

QString defaultPacket(int rating, ColorLabel color, ReviewState state)
{
    const QString label = labelNameForXmp(color);
    QString attrs = QStringLiteral("xmp:Rating=\"%1\"").arg(qBound(0, rating, 5));
    if (!label.isEmpty()) attrs += QStringLiteral(" xmp:Label=\"%1\"").arg(label);
    attrs += QStringLiteral(" pixora:ColorIndex=\"%1\" pixora:ReviewState=\"%2\"")
                 .arg(static_cast<int>(color)).arg(static_cast<int>(state));

    return QStringLiteral("<?xpacket begin=\"\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>")
         + QStringLiteral("<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">")
         + QStringLiteral("<rdf:RDF xmlns:rdf=\"%1\">").arg(QString::fromLatin1(kRdfNs))
         + QStringLiteral("<rdf:Description rdf:about=\"\" xmlns:xmp=\"%1\" xmlns:pixora=\"%2\" %3/>")
               .arg(QString::fromLatin1(kXmpNs), QString::fromLatin1(kPixoraNs), attrs)
         + QStringLiteral("</rdf:RDF></x:xmpmeta>")
         + QStringLiteral("<?xpacket end=\"w\"?>");
}

// ---------- 内嵌 XMP 提取 ----------

QString jpegEmbeddedPacket(const QByteArray &data)
{
    const int pos = data.indexOf(kXmpNs);
    if (pos < 0) return QString();
    // JPEG APP1 的标准布局是「XMP namespace + NUL + xpacket」，
    // 所以 begin/xmpmeta 都在 namespace 之后。旧代码往前找，导致内嵌 XMP
    // 一旦真的写进 JPEG（v1.7 修好 writesEmbedded 后）就永远读不回来。
    const int begin = data.indexOf("<?xpacket", pos);
    const int end = data.indexOf("<?xpacket end", pos);
    if (begin >= 0 && end > begin) {
        const int close = data.indexOf("?>", end);
        if (close > end) return QString::fromUtf8(data.mid(begin, close + 2 - begin));
    }
    const int metaStart = data.indexOf("<x:xmpmeta", pos);
    const int metaEnd = data.indexOf("</x:xmpmeta>", pos);
    if (metaStart >= 0 && metaEnd > metaStart)
        return QString::fromUtf8(data.mid(metaStart, metaEnd + 12 - metaStart));
    return QString();
}

// 仅读取 JPEG 扫描数据前的 APP1 段。非标准文件保留原有的限长查找。
QString readJpegPacket(const QString &path)
{
    constexpr int limit = 4 * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (file.read(2) == QByteArray::fromHex("ffd8")) {
        while (file.pos() < limit) {
            const auto marker = file.read(2);
            if (marker.size() != 2 || quint8(marker.at(0)) != 0xff) break;
            const auto type = quint8(marker.at(1));
            if (type == 0xda || type == 0xd9) return {};
            const auto length = file.read(2);
            if (length.size() != 2) break;
            const int bytes = ((quint8(length.at(0)) << 8) | quint8(length.at(1))) - 2;
            if (bytes < 0 || file.pos() + bytes > limit) break;
            if (type == 0xe1) {
                const auto packet = jpegEmbeddedPacket(file.read(bytes));
                if (!packet.isEmpty()) return packet;
            } else if (!file.seek(file.pos() + bytes)) {
                break;
            }
        }
    }
    if (!file.seek(0)) return {};
    return jpegEmbeddedPacket(file.read(limit));
}

quint32 crc32(const QByteArray &bytes)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (unsigned char b : bytes) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

QByteArray pngChunk(const QByteArray &type, const QByteArray &payload)
{
    QByteArray out;
    quint32 len = static_cast<quint32>(payload.size());
    for (int i = 3; i >= 0; --i) out.push_back(static_cast<char>((len >> (i * 8)) & 0xFF));
    out += type;
    out += payload;
    const quint32 crc = crc32(type + payload);
    for (int i = 3; i >= 0; --i) out.push_back(static_cast<char>((crc >> (i * 8)) & 0xFF));
    return out;
}

QString pngEmbeddedPacket(const QByteArray &data)
{
    int pos = 8;
    while (pos + 12 <= data.size()) {
        quint32 len = 0;
        for (int i = 0; i < 4; ++i) len = (len << 8) | static_cast<unsigned char>(data[pos + i]);
        const QByteArray type = data.mid(pos + 4, 4);
        if (type == "IDAT" || type == "IEND") break;
        if (pos + 12 + static_cast<int>(len) > data.size()) break;
        if (type == "iTXt") {
            const QByteArray payload = data.mid(pos + 8, static_cast<int>(len));
            if (payload.startsWith(kItxtKeyword)) {
                int p = payload.indexOf('\0');
                if (p >= 0) ++p;
                if (p < payload.size() && payload[p] == 0) ++p;
                if (p < payload.size() && payload[p] == 0) ++p;
                const QByteArray lang = payload.mid(p);
                const int langEnd = lang.indexOf('\0');
                const int keyEnd = langEnd >= 0 ? lang.indexOf('\0', langEnd + 1) : -1;
                const int xmlStart = keyEnd >= 0 ? p + keyEnd + 1 : p;
                return QString::fromUtf8(payload.mid(xmlStart));
            }
        }
        pos += 12 + static_cast<int>(len);
    }
    return QString();
}

// TIFF/DNG：IFD0 tag 0x02BC（XMP）
QString tiffEmbeddedPacket(const QByteArray &data)
{
    if (data.size() < 8) return QString();
    const bool little = data.startsWith("II");
    if (!little && !data.startsWith("MM")) return QString();
    auto u16 = [&](int off) -> quint16 {
        if (off + 2 > data.size()) return 0;
        const auto a = static_cast<unsigned char>(data[off]);
        const auto b = static_cast<unsigned char>(data[off + 1]);
        return little ? static_cast<quint16>(a | (b << 8)) : static_cast<quint16>((a << 8) | b);
    };
    auto u32 = [&](int off) -> quint32 {
        if (off + 4 > data.size()) return 0;
        quint32 v = 0;
        if (little) for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(data[off + i]);
        else for (int i = 0; i < 4; ++i) v = (v << 8) | static_cast<unsigned char>(data[off + i]);
        return v;
    };

    const int ifd = static_cast<int>(u32(4));
    if (ifd <= 0 || ifd + 2 > data.size()) return QString();
    const int count = u16(ifd);
    for (int i = 0; i < count; ++i) {
        const int entry = ifd + 2 + i * 12;
        if (entry + 12 > data.size()) break;
        if (u16(entry) != 0x02BC) continue;
        const quint32 len = u32(entry + 4);
        const int off = len <= 4 ? entry + 8 : static_cast<int>(u32(entry + 8));
        if (off > 0 && off + static_cast<int>(len) <= data.size())
            return QString::fromUtf8(data.mid(off, static_cast<int>(len)));
    }
    return QString();
}

// ---------- 内嵌 XMP 写入 ----------

Error atomicReplace(const QString &path, const QByteArray &bytes)
{
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
        return Error::io(QStringLiteral("无法安全替换照片 %1：%2").arg(path, out.errorString()));
    return Error::ok();
}

QByteArray stripRanges(const QByteArray &data, const QVector<QPair<int, int>> &ranges)
{
    QByteArray out;
    out.reserve(data.size());
    int cursor = 0;
    QVector<QPair<int, int>> sorted = ranges;
    std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &r : sorted) {
        if (r.first < cursor || r.second > data.size()) continue;
        out += data.mid(cursor, r.first - cursor);
        cursor = r.second;
    }
    out += data.mid(cursor);
    return out;
}

Error writeJpeg(const QString &path, const QString &packet)
{
    QByteArray data = readAllBytes(path);
    if (data.size() < 4 || !data.startsWith("\xFF\xD8"))
        return Error::io(QStringLiteral("不是合法 JPEG：%1").arg(path));

    QVector<QPair<int, int>> remove;
    int i = 2;
    while (i + 1 < data.size()) {
        if (static_cast<unsigned char>(data[i]) != 0xFF) { ++i; continue; }
        while (i < data.size() && static_cast<unsigned char>(data[i]) == 0xFF) ++i;
        if (i >= data.size()) break;
        const quint8 marker = static_cast<quint8>(data[i++]);
        if (marker == 0xD9 || marker == 0xDA) break;   // SOS 之后不再有元数据段
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;
        if (i + 2 > data.size()) break;
        const int len = (static_cast<unsigned char>(data[i]) << 8) | static_cast<unsigned char>(data[i + 1]);
        if (len < 2 || i + len > data.size()) break;
        const int segStart = i - 2;  // 包含 APP1 标记前的 0xff
        const int segEnd = i + len;
        if (marker == 0xE1 && segEnd - (i + 2) >= 29
            && data.mid(i + 2, 29) == QByteArray(kXmpNs) + '\0')
            remove.append({ segStart, segEnd });
        i = segEnd;
    }

    const QByteArray payload = QByteArray(kXmpNs) + '\0' + packet.toUtf8();
    if (payload.size() + 2 > 65535)
        return Error::io(QStringLiteral("XMP 过大，无法写入 JPEG：%1").arg(path));
    QByteArray segment;
    segment.push_back(static_cast<char>(0xFF));
    segment.push_back(static_cast<char>(0xE1));
    const quint16 segLen = static_cast<quint16>(payload.size() + 2);
    segment.push_back(static_cast<char>((segLen >> 8) & 0xFF));
    segment.push_back(static_cast<char>(segLen & 0xFF));
    segment += payload;

    // stripRanges 的偏移基于 data.mid(2)，需把原区间平移
    QVector<QPair<int, int>> shifted;
    for (const auto &r : remove) shifted.append({ r.first - 2, r.second - 2 });
    QByteArray out = data.left(2) + segment + stripRanges(data.mid(2), shifted);
    return atomicReplace(path, out);
}

Error writePng(const QString &path, const QString &packet)
{
    QByteArray data = readAllBytes(path);
    if (!data.startsWith("\x89PNG\r\n\x1A\n"))
        return Error::io(QStringLiteral("不是合法 PNG：%1").arg(path));

    QByteArray payload(QByteArray(kItxtKeyword) + '\0' + '\0' + '\0' + '\0' + '\0');
    payload += packet.toUtf8();
    const QByteArray chunk = pngChunk("iTXt", payload);

    QByteArray out = data.left(8);
    bool inserted = false;
    int pos = 8;
    while (pos + 12 <= data.size()) {
        quint32 len = 0;
        for (int i = 0; i < 4; ++i) len = (len << 8) | static_cast<unsigned char>(data[pos + i]);
        const QByteArray type = data.mid(pos + 4, 4);
        const int total = 12 + static_cast<int>(len);
        if (pos + total > data.size()) break;
        const bool isXmpItxt = type == "iTXt"
            && data.mid(pos + 8, static_cast<int>(len)).startsWith(kItxtKeyword);
        if (!isXmpItxt) out += data.mid(pos, total);
        if (type == "IHDR" && !inserted) { out += chunk; inserted = true; }
        pos += total;
        if (type == "IEND") break;
    }
    if (!inserted) out += chunk;
    return atomicReplace(path, out);
}

Error writeTiff(const QString &path, const QString &packet)
{
    QByteArray data = readAllBytes(path);
    if (data.size() < 8 || (!data.startsWith("II") && !data.startsWith("MM")))
        return Error::io(QStringLiteral("不是合法 TIFF/DNG：%1").arg(path));
    const bool little = data.startsWith("II");
    auto u16 = [&](int off) -> quint16 {
        const auto a = static_cast<unsigned char>(data[off]);
        const auto b = static_cast<unsigned char>(data[off + 1]);
        return little ? static_cast<quint16>(a | (b << 8)) : static_cast<quint16>((a << 8) | b);
    };
    auto u32 = [&](int off) -> quint32 {
        quint32 v = 0;
        if (little) for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(data[off + i]);
        else for (int i = 0; i < 4; ++i) v = (v << 8) | static_cast<unsigned char>(data[off + i]);
        return v;
    };
    auto put16 = [&](QByteArray &dst, quint16 v) {
        if (little) { dst.push_back(static_cast<char>(v & 0xFF)); dst.push_back(static_cast<char>(v >> 8)); }
        else { dst.push_back(static_cast<char>(v >> 8)); dst.push_back(static_cast<char>(v & 0xFF)); }
    };
    auto put32 = [&](QByteArray &dst, quint32 v) {
        if (little) for (int i = 0; i < 4; ++i) dst.push_back(static_cast<char>((v >> (i * 8)) & 0xFF));
        else for (int i = 3; i >= 0; --i) dst.push_back(static_cast<char>((v >> (i * 8)) & 0xFF));
    };

    const int oldIfd = static_cast<int>(u32(4));
    if (oldIfd <= 0 || oldIfd + 2 > data.size())
        return Error::io(QStringLiteral("TIFF/DNG 缺少 IFD0：%1").arg(path));
    const int count = u16(oldIfd);
    const int nextIfd = static_cast<int>(u32(oldIfd + 2 + count * 12));

    const QByteArray xmp = packet.toUtf8();
    const quint32 newIfd = static_cast<quint32>(data.size());
    const quint32 xmpOffset = newIfd + 2 + static_cast<quint32>(count + 1) * 12 + 4;

    QByteArray tail;
    put16(tail, static_cast<quint16>(count + 1));
    bool replaced = false;
    for (int i = 0; i < count; ++i) {
        const int entry = oldIfd + 2 + i * 12;
        if (u16(entry) == 0x02BC) {
            put16(tail, 0x02BC); put16(tail, 1); put32(tail, static_cast<quint32>(xmp.size()));
            put32(tail, xmpOffset);
            replaced = true;
        } else {
            tail += data.mid(entry, 12);
        }
    }
    if (!replaced) {
        put16(tail, 0x02BC); put16(tail, 1); put32(tail, static_cast<quint32>(xmp.size()));
        put32(tail, xmpOffset);
    }
    put32(tail, static_cast<quint32>(nextIfd));
    tail += xmp;

    QByteArray out = data + tail;
    // 头里的 IFD0 指针指向追加的新 IFD0（不覆盖原 IFD，原数据偏移保持有效）
    for (int i = 0; i < 4; ++i)
        out[4 + i] = static_cast<char>((newIfd >> (little ? i * 8 : (3 - i) * 8)) & 0xFF);
    return atomicReplace(path, out);
}

} // namespace

bool writesEmbedded(const QString &pathOrFormat)
{
    // v1.7：TIFF / DNG 改为 sidecar。旧版 writeTiff() 把整个文件读进 QByteArray，
    // 再在文件尾追加 IFD0 并改写头部指针 —— 对哈苏 Phocus 导出的 16bit TIFF
    // （数百 MB / BigTIFF >4GB）会造成内存暴涨、32 位偏移溢出，直接毁掉原文件，
    // 这正是「哈苏 TIFF 审阅后打不开」的根因。sidecar 保证原文件字节完全不变，
    // Lightroom / Phocus 均按标准读取同名 .xmp。
    static const QSet<QString> embedded = { QStringLiteral("JPG"), QStringLiteral("JPEG"),
        QStringLiteral("PNG") };
    // 兼容两种调用：完整路径或裸格式名。旧版直接对整条路径 toUpper() 比较，
    // 导致 JPEG 实际永远走 sidecar（与文档不符）；这里统一取后缀。
    const QString suffix = QFileInfo(pathOrFormat).suffix().trimmed().toUpper();
    const QString key = suffix.isEmpty() ? pathOrFormat.trimmed().toUpper() : suffix;
    return embedded.contains(key);
}

QString sidecarPath(const QString &imagePath)
{
    const QFileInfo fi(imagePath);
    return QDir(fi.absolutePath()).filePath(fi.completeBaseName() + QStringLiteral(".xmp"));
}

Meta parsePacket(const QString &packet)
{
    Meta m;
    if (packet.isEmpty()) return m;
    m.found = true;
    const QString r = attrValue(packet, QStringLiteral("xmp:Rating"));
    if (!r.isEmpty()) m.rating = qBound(0, r.toInt(), 5);
    const QString label = attrValue(packet, QStringLiteral("xmp:Label"));
    if (!label.isEmpty()) m.color = labelFromXmp(label);
    const QString idx = attrValue(packet, QStringLiteral("pixora:ColorIndex"));
    if (!idx.isEmpty()) m.color = static_cast<ColorLabel>(qBound(0, idx.toInt(), 6));
    const QString st = attrValue(packet, QStringLiteral("pixora:ReviewState"));
    if (!st.isEmpty()) m.state = static_cast<ReviewState>(qBound(0, st.toInt(), 2));
    return m;
}

QString existingPacket(const QString &imagePath)
{
    const QString side = sidecarPath(imagePath);
    const bool hasSidecar = QFile::exists(side);
    if (hasSidecar && !writesEmbedded(imagePath)) {
        const QByteArray b = readAllBytes(side);
        if (!b.isEmpty()) return QString::fromUtf8(b);
    }
    const QString suffix = QFileInfo(imagePath).suffix().toUpper();
    if (writesEmbedded(imagePath)) {
        const QString embedded = suffix == QStringLiteral("PNG")
            ? pngEmbeddedPacket(readAllBytes(imagePath, 4 * 1024 * 1024)) : readJpegPacket(imagePath);
        if (!embedded.isEmpty() || !hasSidecar) return embedded;
        // 同名 RAW 的 sidecar 不能被误当成 JPG 的星级或写回 JPG。
        const QFileInfo info(imagePath);
        const QString prefix = info.absoluteDir().filePath(info.completeBaseName() + QLatin1Char('.'));
        for (const auto &ext : formats::rawSuffixes())
            if (QFile::exists(prefix + ext) || QFile::exists(prefix + ext.toUpper())) return {};
        return QString::fromUtf8(readAllBytes(side));
    }
    if (suffix == QStringLiteral("TIF") || suffix == QStringLiteral("TIFF") || suffix == QStringLiteral("DNG"))
        return tiffEmbeddedPacket(readAllBytes(imagePath, 4 * 1024 * 1024));
    return QString();
}

Meta read(const QString &imagePath)
{
    return parsePacket(existingPacket(imagePath));
}

QString buildPacket(int rating, ColorLabel color, ReviewState state, const QString &basePacket)
{
    if (basePacket.trimmed().isEmpty() || !basePacket.contains(QStringLiteral("rdf:Description")))
        return defaultPacket(rating, color, state);

    QString packet = basePacket;
    for (const QString attr : { QStringLiteral("xmp:Rating"), QStringLiteral("xmp:Label"),
                                QStringLiteral("pixora:ColorIndex"), QStringLiteral("pixora:ReviewState") })
        removeAttr(packet, attr);

    QStringList attrs;
    attrs << QStringLiteral("xmp:Rating=\"%1\"").arg(qBound(0, rating, 5));
    const QString label = labelNameForXmp(color);
    if (!label.isEmpty()) attrs << QStringLiteral("xmp:Label=\"%1\"").arg(label);
    attrs << QStringLiteral("pixora:ColorIndex=\"%1\"").arg(static_cast<int>(color));
    attrs << QStringLiteral("pixora:ReviewState=\"%1\"").arg(static_cast<int>(state));
    upsertDescriptionAttrs(packet, attrs);
    return packet;
}

Error write(const QString &imagePath, int rating, ColorLabel color, ReviewState state)
{
    // 保存时重新检查路径，防止扫描后原片或 sidecar 被替换成指向另一张照片的链接。
    const QFileInfo image(imagePath);
    if (image.isSymLink() || (!writesEmbedded(imagePath) && QFileInfo(sidecarPath(imagePath)).isSymLink()))
        return Error::io(QStringLiteral("拒绝通过符号链接写入照片信息：%1").arg(imagePath));
    const QString packet = buildPacket(rating, color, state, existingPacket(imagePath));
    if (!writesEmbedded(imagePath)) {
        QSaveFile f(sidecarPath(imagePath));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return Error::io(QStringLiteral("无法写入 XMP sidecar：%1").arg(f.errorString()));
        const QByteArray bytes = packet.toUtf8();
        if (f.write(bytes) != bytes.size() || !f.commit())
            return Error::io(QStringLiteral("写入 XMP sidecar 失败：%1").arg(f.errorString()));
        return Error::ok();
    }

    const QString suffix = QFileInfo(imagePath).suffix().toUpper();
    if (suffix == QStringLiteral("JPG") || suffix == QStringLiteral("JPEG")) return writeJpeg(imagePath, packet);
    if (suffix == QStringLiteral("PNG")) return writePng(imagePath, packet);
    if (suffix == QStringLiteral("TIF") || suffix == QStringLiteral("TIFF") || suffix == QStringLiteral("DNG"))
        return writeTiff(imagePath, packet);
    // 未知可嵌入格式：退化为 sidecar，绝不冒险写原文件
    QSaveFile f(sidecarPath(imagePath));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error::io(f.errorString());
    const QByteArray bytes = packet.toUtf8();
    if (f.write(bytes) != bytes.size() || !f.commit())
        return Error::io(f.errorString());
    return Error::ok();
}

} // namespace XmpMetadata
} // namespace pixora
