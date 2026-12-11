#include "ColorProfile.h"
#include "PhotoFormats.h"

#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>

namespace pixora {
namespace {

constexpr int kHeadLimit = 512 * 1024;   // EXIF Make / ICC 头都在这范围内

quint16 be16(const unsigned char *p)
{
    return quint16((quint16(p[0]) << 8) | p[1]);
}

quint32 be32(const unsigned char *p)
{
    return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3];
}

quint16 le16(const unsigned char *p)
{
    return quint16(quint16(p[1]) << 8 | p[0]);
}

quint32 le32(const unsigned char *p)
{
    return quint32(p[3]) << 24 | quint32(p[2]) << 16 | quint32(p[1]) << 8 | p[0];
}

// ---------- TIFF ICC ----------

// 在经典 TIFF（magic 42）或 BigTIFF（magic 43）的 IFD0 里找 tag 0x8773。
// 哈苏 Phocus 导出的 16bit TIFF 可能超过 4GB 使用 BigTIFF，两者都要支持。
// ICC 数据块可能位于文件尾部（远超出头部读取窗口），因此拿到偏移后按需 seek 读取。
QByteArray tiffIcc(const QString &path, const QByteArray &head)
{
    if (head.size() < 16 || !(head.startsWith("II") || head.startsWith("MM"))) return QByteArray();
    const bool little = head.startsWith("II");
    const auto u16 = [&](int off) { return little ? le16(reinterpret_cast<const unsigned char *>(head.constData() + off))
                                                  : be16(reinterpret_cast<const unsigned char *>(head.constData() + off)); };
    const auto u32 = [&](int off) { return little ? le32(reinterpret_cast<const unsigned char *>(head.constData() + off))
                                                  : be32(reinterpret_cast<const unsigned char *>(head.constData() + off)); };
    const auto u64 = [&](int off) -> quint64 {
        quint64 a = u32(off), b = u32(off + 4);
        return little ? (b << 32) | a : (a << 32) | b;
    };

    const quint16 magic = u16(2);
    qint64 ifd = 0;
    int entrySize = 0;
    if (magic == 42) {
        ifd = u32(4);
        entrySize = 12;
    } else if (magic == 43 && u16(4) == 8) {
        ifd = static_cast<qint64>(u64(8));
        entrySize = 20;
    } else {
        return QByteArray();
    }
    if (ifd <= 0 || ifd + 2 > head.size()) return QByteArray();

    const int count = u16(int(ifd));
    for (int i = 0; i < count; ++i) {
        const int off = int(ifd) + 2 + i * entrySize;
        if (off + entrySize > head.size()) break;
        if (u16(off) != 0x8773) continue;              // ICC Profile tag
        quint64 size = 0, valueOff = 0;
        if (magic == 42) {
            size = u32(off + 4);
            valueOff = u32(off + 8);
        } else {
            size = u64(off + 4);
            valueOff = u64(off + 12);
        }
        if (size == 0 || size > 4 * 1024 * 1024) return QByteArray();
        if (valueOff + size > static_cast<quint64>(head.size())) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly) || !f.seek(static_cast<qint64>(valueOff))) return QByteArray();
            return f.read(int(size));
        }
        return head.mid(int(valueOff), int(size));
    }
    return QByteArray();
}

// ---------- JPEG ICC ----------

QByteArray jpegIcc(const QByteArray &head, const QString &path)
{
    static const QByteArray key("ICC_PROFILE\0", 12);
    QByteArray chunks;
    int seqExpected = 1;
    int seqTotal = 1;

    auto scan = [&](const QByteArray &data) {
        int pos = 0;
        while (pos + 4 < data.size()) {
            if (quint8(data[pos]) != 0xFF || quint8(data[pos + 1]) != 0xE2) { ++pos; continue; }
            const int len = be16(reinterpret_cast<const unsigned char *>(data.constData() + pos + 2));
            if (len < 14 || pos + 2 + len > data.size()) break;
            const QByteArray payload = data.mid(pos + 4, len - 2);
            if (!payload.startsWith(key)) { pos += 2 + len; continue; }
            const int seq = quint8(payload[12]);
            const int total = quint8(payload[13]);
            if (total < 1 || seq < 1 || seq > total) { pos += 2 + len; continue; }
            if (seq != seqExpected) { pos += 2 + len; continue; }
            chunks += payload.mid(14);
            seqExpected = seq + 1;
            seqTotal = total;
            pos += 2 + len;
        }
    };

    scan(head);
    // 内嵌 ICC 可能落在 512KB 之外（罕见），按需再读更大范围
    if (seqExpected <= seqTotal) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            QByteArray rest = f.read(4 * 1024 * 1024);
            chunks.clear();
            seqExpected = 1;
            scan(rest);
        }
    }
    return chunks;
}

// ---------- ICC desc ----------

QString textTag(const QByteArray &icc, const char *signature)
{
    if (icc.size() < 132) return QString();
    const auto *p = reinterpret_cast<const unsigned char *>(icc.constData());
    const int n = int(be32(p + 128));
    if (n <= 0 || n > 1024 || 132 + n * 12 > icc.size()) return QString();
    for (int i = 0; i < n; ++i) {
        const int off = 132 + i * 12;
        if (qstrncmp(icc.constData() + off, signature, 4) != 0) continue;
        const quint64 tagOff = be32(p + off + 4);
        const quint64 tagLen = be32(p + off + 8);
        if (tagOff + 8 > static_cast<quint64>(icc.size())) return QString();
        const auto *tag = p + int(tagOff);
        // 'desc' 类型：4 字节类型 + 4 保留 + 4 字节 ASCII 长度 + 文本
        if (tagLen >= 12 && qstrncmp(reinterpret_cast<const char *>(tag), "desc", 4) == 0) {
            const quint32 len = be32(tag + 8);
            if (len == 0 || len > 4096 || tagOff + 12 + len > static_cast<quint64>(icc.size())) return QString();
            const QByteArray text = icc.mid(int(tagOff) + 12, int(len));
            return QString::fromLatin1(text.constData(), int(qstrnlen(text.constData(), text.size()))).trimmed();
        }
        // 'mluc' 多语言：跳过，交给调用方用文件头兜底
    }
    return QString();
}

} // namespace

bool ColorProfile::isHasselblad(const QString &path)
{
    const QFileInfo fi(path);
    const QString suffix = fi.suffix().toLower();
    if (suffix == QStringLiteral("3fr") || suffix == QStringLiteral("fff")) return true;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = f.read(kHeadLimit);
    if (head.isEmpty()) return false;
    // EXIF Make 通常是 IFD0 里的 ASCII "Hasselblad"，按字节大小写不敏感搜索，
    // 避开完整 EXIF 解析的成本与失败分支。
    const bool makeMatch = QString::fromLatin1(head.constData(), qMin(head.size(), 64 * 1024))
        .contains(QStringLiteral("hasselblad"), Qt::CaseInsensitive);
    if (makeMatch) return true;
    // Phocus 导出的 TIFF 未必写 Make，但内嵌 ICC 一定是 Hasselblad RGB / L*RGB。
    if (head.startsWith("II") || head.startsWith("MM")) {
        const QByteArray icc = tiffIcc(path, head);
        if (!icc.isEmpty())
            return iccDescription(icc).contains(QStringLiteral("hasselblad"), Qt::CaseInsensitive);
    }
    return false;
}

QByteArray ColorProfile::embeddedIcc(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    const QByteArray head = f.read(kHeadLimit);
    if (head.isEmpty()) return QByteArray();
    if (head.startsWith("II") || head.startsWith("MM")) return tiffIcc(path, head);
    if (quint8(head[0]) == 0xFF && quint8(head[1]) == 0xD8) return jpegIcc(head, path);
    return QByteArray();
}

QString ColorProfile::iccDescription(const QByteArray &icc)
{
    return textTag(icc, "desc");
}

QImage ColorProfile::toDisplayColorSpace(QImage image)
{
    if (image.isNull()) return image;
    const QColorSpace cs = image.colorSpace();
    if (cs.isValid() && cs.colorModel() == QColorSpace::ColorModel::Rgb) {
        // Qt 已成功解析内嵌 ICC（含哈苏 RGB 矩阵曲线）；转换到 sRGB 供 QML 显示。
        // 不改动原文件，只转换内存中的像素。
        image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    }
    // QML / QQuickImageProvider 只稳定支持 8 位 ARGB32；16bit TIFF 必须规整。
    if (image.format() != QImage::Format_ARGB32 && image.format() != QImage::Format_RGB32)
        image = image.convertToFormat(QImage::Format_ARGB32);
    return image;
}

bool ColorProfile::injectIccIntoJpeg(QByteArray &jpeg, const QByteArray &icc)
{
    if (jpeg.size() < 4 || quint8(jpeg[0]) != 0xFF || quint8(jpeg[1]) != 0xD8
        || icc.isEmpty() || icc.size() > 64 * 1024 * 1024)
        return false;

    // 先移除已有的 ICC_PROFILE APP2，保证只有一个配置生效。
    int pos = 2;
    while (pos + 4 <= jpeg.size()) {
        if (quint8(jpeg[pos]) != 0xFF) { ++pos; continue; }
        const quint8 marker = quint8(jpeg[pos + 1]);
        if (marker == 0x00 || marker == 0xFF) { pos += 2; continue; }
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            pos += 2; continue;
        }
        // SOS 之后是熵编码数据，绝不能继续扫 marker（可能把图像数据当段删掉）
        if (marker == 0xDA || marker == 0xD9) break;
        const int len = be16(reinterpret_cast<const unsigned char *>(jpeg.constData() + pos + 2));
        if (len < 2 || pos + 2 + len > jpeg.size()) break;
        const QByteArray payload = jpeg.mid(pos + 4, len - 2);
        if (marker == 0xE2 && payload.startsWith(QByteArray("ICC_PROFILE\0", 12))) {
            jpeg.remove(pos, 2 + len);
            continue;
        }
        pos += 2 + len;
    }

    const int maxChunk = 65533 - 14;   // APP2 长度字段最大 65533，扣除标记/长度/key/序号
    const int total = (icc.size() + maxChunk - 1) / maxChunk;
    if (total > 255) return false;
    QByteArray segments;
    for (int seq = 1; seq <= total; ++seq) {
        const QByteArray chunk = icc.mid((seq - 1) * maxChunk, maxChunk);
        const int segLen = 2 + 12 + chunk.size();
        segments.push_back(char(0xFF));
        segments.push_back(char(0xE2));
        segments.push_back(char((segLen >> 8) & 0xFF));
        segments.push_back(char(segLen & 0xFF));
        segments += QByteArray("ICC_PROFILE\0", 12);
        segments.push_back(char(seq));
        segments.push_back(char(total));
        segments += chunk;
    }
    jpeg.insert(2, segments);
    return true;
}

bool ColorProfile::encodeJpeg(const QString &source, QByteArray &out, int quality, QString *error)
{
    const QFileInfo fi(source);
    // RAW 是有损转码无法保色的容器：不转码，调用方原样复制。
    if (formats::isRawSuffix(fi.suffix())) {
        if (error) *error = QStringLiteral("RAW 不做转码，已保留原文件");
        return false;
    }

    QImageReader reader(source);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        if (error) *error = reader.errorString();
        return false;
    }

    const QByteArray icc = embeddedIcc(source);
    // 禁用 Qt 自己的 ICC 写入（QColorSpace 无法表达 L*RGB 的 700 点曲线），
    // 随后手工把原始 ICC 以 APP2 段注入，保证哈苏色彩定义完整保留。
    image.setColorSpace(QColorSpace());
    if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32)
        image = image.convertToFormat(QImage::Format_RGB32);

    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法创建 JPEG 缓冲区");
        return false;
    }
    QImageWriter writer(&buffer, "jpeg");
    writer.setQuality(qBound(1, quality, 100));
    if (!writer.write(image)) {
        if (error) *error = writer.errorString();
        return false;
    }
    buffer.close();

    if (!icc.isEmpty() && !injectIccIntoJpeg(bytes, icc)) {
        if (error) *error = QStringLiteral("无法嵌入原始 ICC 配置");
        return false;
    }
    out = bytes;
    return true;
}

} // namespace pixora
