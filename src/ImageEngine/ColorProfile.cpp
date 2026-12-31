#include "ColorProfile.h"
#include "PhotoFormats.h"

#include <QBuffer>
#include <QtEndian>
#include <utility>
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

// TIFF 的目录与配置都可能位于文件尾。只读取计数、有限的目录项和配置。
QByteArray tiffIcc(const QString &path, const QByteArray &head)
{
    if (head.size() < 16) return {};
    const bool little = head.startsWith("II");
    auto number = [little](const char *data, int width) -> quint64 {
        if (width == 2) return little ? qFromLittleEndian<quint16>(data) : qFromBigEndian<quint16>(data);
        if (width == 4) return little ? qFromLittleEndian<quint32>(data) : qFromBigEndian<quint32>(data);
        return little ? qFromLittleEndian<quint64>(data) : qFromBigEndian<quint64>(data);
    };
    const auto magic = number(head.constData() + 2, 2);
    const bool big = magic == 43;
    if (!big && magic != 42) return {};
    if (big && (number(head.constData() + 4, 2) != 8 || number(head.constData() + 6, 2))) return {};
    const int width = big ? 8 : 4;
    const int countWidth = big ? 8 : 2;
    const int entrySize = big ? 20 : 12;
    const auto offset = number(head.constData() + width, width);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto length = quint64(file.size());
    if (!offset || offset > length || length - offset < quint64(countWidth) || !file.seek(offset)) return {};
    const auto countData = file.read(countWidth);
    if (countData.size() != countWidth) return {};
    const auto count = number(countData.constData(), countWidth);
    if (!count || count > 65536 || count > (length - offset - countWidth) / entrySize) return {};
    const auto entries = file.read(count * entrySize);
    for (int off = 0; off + entrySize <= entries.size(); off += entrySize) {
        const auto *entry = entries.constData() + off;
        if (number(entry, 2) != 0x8773) continue;
        const auto size = number(entry + 4, width);
        const auto start = number(entry + 4 + width, width);
        if (size < 128 || size > 4 * 1024 * 1024 || start > length || size > length - start) return {};
        if (!file.seek(start)) return {};
        const auto icc = file.read(size);
        return quint64(icc.size()) == size ? icc : QByteArray();
    }
    return {};
}

// ---------- JPEG ICC ----------

QByteArray jpegIcc(QFile &file)
{
    static const QByteArray key("ICC_PROFILE\0", 12);
    // 顺序解析 APP2，遇到 SOS 即停止，避免把熵编码或 EXIF 缩略图认作主图配置。
    if (!file.seek(2)) return {};
    QVector<QByteArray> parts;
    int received = 0;
    while (file.pos() < 32 * 1024 * 1024) {
        char prefix, marker;
        if (!file.getChar(&prefix) || quint8(prefix) != 0xff) break;
        do {
            if (!file.getChar(&marker)) return {};
        } while (quint8(marker) == 0xff);
        const auto type = quint8(marker);
        if (type == 0xda || type == 0xd9) break;
        if (type == 1 || (type >= 0xd0 && type <= 0xd7)) continue;
        const auto bytes = file.read(2);
        if (bytes.size() != 2) return {};
        const int len = qFromBigEndian<quint16>(bytes.constData()) - 2;
        if (len < 0 || len > file.size() - file.pos()) return {};
        if (type != 0xe2) {
            if (!file.seek(file.pos() + len)) return {};
            continue;
        }
        const auto payload = file.read(len);
        if (!payload.startsWith(key)) continue;
        if (payload.size() != len || len <= 14) return {};
        const int seq = quint8(payload[12]);
        const int total = quint8(payload[13]);
        if (!seq || seq > total) return {};
        if (parts.isEmpty()) parts.resize(total);
        if (parts.size() != total || !parts[seq - 1].isEmpty()) return {};
        parts[seq - 1] = payload.mid(14);
        ++received;
    }
    if (received != parts.size()) return {};
    QByteArray result;
    for (const auto &part : std::as_const(parts)) result += part;
    return result;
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
    const QByteArray head = f.read(16);
    if (head.size() < 2) return QByteArray();
    if (head.startsWith("II") || head.startsWith("MM")) return tiffIcc(path, head);
    if (quint8(head[0]) == 0xFF && quint8(head[1]) == 0xD8) return jpegIcc(f);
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
        || icc.isEmpty() || icc.size() > 255 * (65533 - 14))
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
        const int segLen = 2 + 12 + 2 + chunk.size(); // 长度字段、签名、序号与总数、数据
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

    QByteArray icc = embeddedIcc(source);
    if (icc.isEmpty() && image.colorSpace().isValid())
        icc = image.colorSpace().iccProfile();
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
