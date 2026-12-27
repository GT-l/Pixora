#include "ImageDecodeTask.h"
#include "ColorProfile.h"
#include "RawMetadata.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>

#include <algorithm>

#ifdef Q_OS_MACOS
#include <QProcess>
#endif

namespace pixora {

#ifdef Q_OS_MACOS
// Qt 图像插件不支持的 HEIC / RAW 等格式，退回到 macOS Quick Look 生成缩略图。
// 只在解码失败时触发，正常 JPEG/PNG 不经过此路径。
static QImage quickLookFallback(const QString &path, const QSize &size, bool highRes)
{
    QTemporaryDir outDir;
    if (!outDir.isValid()) return QImage();

    const int px = highRes ? 2560
                           : qBound(128, size.isValid() ? qMax(size.width(), size.height()) : 512, 1024);
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/qlmanage"),
               { QStringLiteral("-t"), QStringLiteral("-s"), QString::number(px),
                 QStringLiteral("-o"), outDir.path(), path });
    if (!proc.waitForFinished(20000)) {
        proc.kill();
        // 必须等进程真正退出：否则 QProcess 析构时会打印
        // "QProcess: Destroyed while process is still running"，兜底静默失效（v1.4.8）
        proc.waitForFinished(3000);
        return QImage();
    }

    const QDir dir(outDir.path());
    const QStringList files = dir.entryList({ QStringLiteral("*.png") }, QDir::Files, QDir::Name);
    if (files.isEmpty()) return QImage();

    QImage image(dir.filePath(files.first()));
    if (image.isNull()) return QImage();
    if (!size.isEmpty() && (image.width() > size.width() || image.height() > size.height()))
        image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}
#endif

namespace {

struct JpegSegment {
    qint64 start = 0;
    qint64 length = 0;
};

// 带窗口缓冲的顺序字节游标：避免逐字节 read() 的系统调用开销。
struct ByteCursor {
    QFile &file;
    qint64 limit = 0;
    qint64 base = 0;
    QByteArray buf;
    static constexpr int kChunk = 256 * 1024;

    ByteCursor(QFile &f, qint64 l) : file(f), limit(l) {}

    int at(qint64 pos)
    {
        if (pos < 0 || pos >= limit) return -1;
        if (pos >= base && pos < base + buf.size()) return quint8(buf.at(int(pos - base)));
        if (!file.seek(pos)) return -1;
        buf = file.read(qMin<qint64>(kChunk, limit - pos));
        base = pos;
        if (buf.isEmpty()) return -1;
        return quint8(buf.at(0));
    }

    // 从 pos 起找下一个 value 字节的绝对位置；找不到返回 -1。
    // 熵编码区有连续几 MB 的非 marker 数据，逐字节 at() 太慢，靠块内 indexOf 跳。
    qint64 findByte(qint64 pos, char value)
    {
        while (pos >= 0 && pos < limit) {
            if (pos < base || pos >= base + buf.size()) {
                if (!file.seek(pos)) return -1;
                buf = file.read(qMin<qint64>(kChunk, limit - pos));
                base = pos;
                if (buf.isEmpty()) return -1;
            }
            const int idx = buf.indexOf(value, int(pos - base));
            if (idx >= 0) return base + idx;
            pos = base + buf.size();
        }
        return -1;
    }
};

// 按 JPEG marker 结构遍历，返回包含 EOI 的真实结束偏移（不完整返回 -1）。
//
// 为什么不能用「裸扫 FF D9」：APP1(Exif) 段内部常常嵌着一张完整的 EXIF 缩略图
// （自己的 SOI..EOI）。裸扫会在缩略图的 EOI 处误判主图结束，把段截断在
// APP1 中间——解码必然失败。富士 RAF 的预览 JPEG 正是这种结构，所以旧版
// 出现「RAF 完全无法解析」（v1.5.5 修复）。
// 正确做法：每个带长度的段整段跳过（段内嵌的任何字节都不参与判断），
// 只有 SOS 之后的熵编码数据才逐字节找 EOI，并正确跳过 FF00 转义。
qint64 jpegExtentAt(ByteCursor &cur, qint64 soiStart)
{
    qint64 pos = soiStart + 2;           // 跳过 SOI
    while (pos + 1 < cur.limit) {
        const int b0 = cur.at(pos);
        if (b0 < 0) return -1;
        if (b0 != 0xFF) {
            // 熵编码数据：跳到下一个 0xFF（可能是 marker 或 FF00 转义）
            const qint64 next = cur.findByte(pos, char(0xFF));
            if (next < 0) return -1;
            pos = next;
            continue;
        }
        const int m = cur.at(pos + 1);
        if (m < 0) return -1;
        if (m == 0xFF) { ++pos; continue; }                       // 填充字节
        if (m == 0xD9) return pos + 2;                            // EOI：段结束
        if (m == 0xD8) { pos += 2; continue; }                    // 异常嵌套 SOI，跳过
        if (m >= 0xD0 && m <= 0xD7) { pos += 2; continue; }       // RSTn 无长度
        if (m == 0x01) { pos += 2; continue; }                    // TEM 无长度
        if (m == 0x00) { pos += 2; continue; }                    // 熵编码区 FF00 转义
        const int l0 = cur.at(pos + 2);
        const int l1 = cur.at(pos + 3);
        if (l0 < 0 || l1 < 0) return -1;
        const int len = (l0 << 8) | l1;
        if (len < 2) return -1;
        pos += 2 + len;                                           // 整段跳过（含 SOS 头）
        if (pos > cur.limit) return -1;
    }
    return -1;
}

// 扫描文件内的 JPEG 段（SOI..EOI），每段用结构遍历确定真实边界。
QVector<JpegSegment> scanJpegSegments(const QString &path, qint64 maxBytes)
{
    QVector<JpegSegment> segments;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return segments;
    const qint64 limit = qMin<qint64>(file.size(), maxBytes);
    ByteCursor cur(file, limit);

    qint64 pos = 0;
    while (pos + 1 < limit) {
        const int b0 = cur.at(pos);
        if (b0 < 0) break;
        if (b0 != 0xFF) {
            const qint64 next = cur.findByte(pos, char(0xFF));
            if (next < 0) break;
            pos = next;
            continue;
        }
        const int b1 = cur.at(pos + 1);
        if (b1 < 0) break;
        if (b1 != 0xD8) { ++pos; continue; }
        const qint64 end = jpegExtentAt(cur, pos);
        if (end > pos) {
            segments.append({ pos, end - pos });
            pos = end;
        } else {
            ++pos;
        }
    }
    return segments;
}

// 富士 RAF：文件头里直接写着预览 JPEG 的偏移与长度（见 RawMetadata::rafPreviewRange），
// 比全文件扫描更快也更可靠，作为首选候选段。

QImage decodeJpegBytes(QByteArray jpeg, const QSize &maxSize)
{
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::ReadOnly)) return QImage();
    QImageReader reader(&buffer, "jpeg");
    reader.setAutoTransform(true);   // 内嵌 JPEG 自带 EXIF 方向时同样要应用
    if (maxSize.isValid() && maxSize.width() > 0) {
        const QSize native = reader.size();
        if (!native.isEmpty() && (native.width() > maxSize.width() || native.height() > maxSize.height()))
            reader.setScaledSize(native.scaled(maxSize, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull()) return QImage();
    if (!maxSize.isEmpty() && (image.width() > maxSize.width() || image.height() > maxSize.height()))
        image = image.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

} // namespace

// RAW 文件通常内嵌一或多张 JPEG 预览图（相机生成的小图/中图/大图）。
// Qt 没有通用 RAW 解码器，因此扫描 SOI(FFD8FF)/EOI(FFD9) 找出所有 JPEG 段：
// - 预览（大图）取最大段，保证画质；
// - 缩略图取「能覆盖所需分辨率的最小段」，避免解码几十 MP 的全尺寸预览，
//   这是 RAW 首次加载慢的主因。
// 覆盖 CR2/CR3/NEF/ARW/DNG/RAF/ORF/RW2 等格式（Windows / macOS 均可用）。
static QImage extractEmbeddedJpeg(const QString &path, const QSize &maxSize, bool highRes)
{
    const QFileInfo fi(path);
    if (!fi.exists() || fi.size() <= 0 || fi.size() > 512LL * 1024 * 1024)
        return QImage();   // 常见 RAW 在 20–120MB；超过 512MB 不做扫描，避免内存峰值

    QVector<JpegSegment> segments = scanJpegSegments(path, fi.size());
    // RAF 头里写明的预览段最权威：扫描可能因为容器布局拿不到，或拿到的边界不理想。
    const QPair<qint64, qint64> rafRange = RawMetadata::rafPreviewRange(path);
    const JpegSegment raf{ rafRange.first, rafRange.second };
    if (raf.length > 0) {
        bool duplicated = false;
        for (const JpegSegment &s : segments) {
            if (s.start == raf.start) { duplicated = true; break; }
        }
        if (!duplicated) segments.prepend(raf);
    }
    if (segments.isEmpty()) return QImage();

    // 选段：先过滤过小的噪声片段
    QVector<JpegSegment> valid;
    for (const JpegSegment &s : segments) {
        if (s.length >= 1024) valid.append(s);
    }
    if (valid.isEmpty()) return QImage();

    // 候选段按优先级排序，逐个尝试解码：任一成功就返回。
    // 旧版只挑一段，且在没有 ≥48KB 段时退回「最小段」——微信转码过的 RAW
    // 内嵌段常常全部 <48KB，最小段往往是损坏/极小片段，导致缩略图永久黑屏，
    // 而预览走最大段正常，于是出现「能预览、首页看不到图」（v1.5.3 用户实测）。
    QVector<JpegSegment> candidates;
    const auto isRafSegment = [&raf](const JpegSegment &s) {
        return raf.length > 0 && s.start == raf.start;
    };
    if (raf.length > 0) candidates.append(raf);   // RAF 头声明段永远第一优先

    QVector<JpegSegment> pool;
    for (const JpegSegment &s : valid) {
        if (!isRafSegment(s)) pool.append(s);
    }

    if (highRes) {
        // 预览：最大段优先，画质最好
        std::sort(pool.begin(), pool.end(),
                  [](const JpegSegment &a, const JpegSegment &b) { return a.length > b.length; });
        candidates.append(pool);
    } else {
        // 缩略图：先试 ≥48KB 中最小的一段（够清晰又不解码全尺寸预览）
        JpegSegment preferred;
        bool found = false;
        for (const JpegSegment &s : pool) {
            if (s.length < 48 * 1024) continue;
            if (!found || s.length < preferred.length) { preferred = s; found = true; }
        }
        if (found) candidates.append(preferred);
        // 再按长度降序加入其余段作为兜底：大段通常更完整、可解码
        QVector<JpegSegment> rest;
        for (const JpegSegment &s : pool) {
            if (found && s.start == preferred.start && s.length == preferred.length) continue;
            rest.append(s);
        }
        std::sort(rest.begin(), rest.end(),
                  [](const JpegSegment &a, const JpegSegment &b) { return a.length > b.length; });
        candidates.append(rest);
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QImage();
    for (const JpegSegment &segment : candidates) {
        file.seek(segment.start);
        const QByteArray jpeg = file.read(segment.length);
        if (jpeg.isEmpty()) continue;
        QImage image = decodeJpegBytes(jpeg, maxSize);
        if (image.isNull()) continue;   // 这段坏了，继续试下一段
        file.close();

        // RAW 自身的 EXIF Orientation 才是权威方向（内嵌 JPEG 多半没有 EXIF），
        // 按相机方向做镜像/旋转，保证与实际拍摄方向一致。
        const int orientation = RawMetadata::orientation(path);
        if (orientation > 1) image = RawMetadata::applyOrientation(image, orientation);
        return image;
    }
    file.close();
    return QImage();
}

// 哈苏 Phocus 导出的 TIFF 常见两种「Qt 第一次读不出来」的情况：
// 1. tiled TIFF + setScaledSize：libtiff 的缩放读取路径对 tile 布局支持不完整；
// 2. 16-bit / 非常规 photometric：scaledSize 解码失败但全尺寸解码正常。
// 两种都先重试「不缩放读取 + 手动缩放」，绝不直接报「无法解码」。
static QImage readImageWithScaleFallback(const QString &path, const QSize &maxSize,
                                         QString *errorOut = nullptr,
                                         QImageIOHandler::Transformations *transformOut = nullptr)
{
    if (transformOut) *transformOut = QImageIOHandler::TransformationNone;
    QImageReader reader(path);
    reader.setAutoTransform(true);   // EXIF Orientation 必须在解码时处理
    if (maxSize.isValid() && maxSize.width() > 0) {
        const QSize native = reader.size();
        if (!native.isEmpty() && (native.width() > maxSize.width() || native.height() > maxSize.height()))
            reader.setScaledSize(native.scaled(maxSize, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull() && maxSize.isValid() && maxSize.width() > 0) {
        QImageReader plain(path);
        plain.setAutoTransform(true);
        image = plain.read();
        if (!image.isNull() && (image.width() > maxSize.width() || image.height() > maxSize.height()))
            image = image.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (errorOut && image.isNull()) *errorOut = plain.errorString();
        if (transformOut && !image.isNull()) *transformOut = plain.transformation();
        return image;
    }
    if (errorOut && image.isNull()) *errorOut = reader.errorString();
    if (transformOut && !image.isNull()) *transformOut = reader.transformation();
    return image;
}

ImageDecodeTask::ImageDecodeTask(QString photoId, QString path, QSize requestedSize,
                                 bool highRes, quint64 generation)
    : m_photoId(std::move(photoId))
    , m_path(std::move(path))
    , m_requestedSize(requestedSize)
    , m_highRes(highRes)
    , m_generation(generation)
{
    setAutoDelete(true);
}

void ImageDecodeTask::run()
{
    const QFileInfo fi(m_path);
    if (!fi.exists() || !fi.isReadable()) {
        emit failed(m_photoId, QStringLiteral("文件不存在或不可读：%1").arg(m_path), m_generation);
        return;
    }

    QString decodeError;
    QImageIOHandler::Transformations appliedTransform = QImageIOHandler::TransformationNone;
    QImage image = readImageWithScaleFallback(m_path, m_requestedSize, &decodeError,
                                              &appliedTransform);
    if (image.isNull()) {
        // RAW 容器：优先提取文件内嵌的 JPEG 预览（跨平台）。
        // 哈苏 3FR/FFF 是 TIFF 容器，里面就有一张 IFD0 的 JPEG 预览，
        // 走这条路径才能在 Windows 上也看到图（macOS 另有 ImageIO 兜底）。
        // 普通 JPEG/PNG 解码失败（14/16 位精度、损坏、非常规色彩空间）绝不能走这条路径：
        // 对普通 JPEG 扫描 SOI/EOI 会截出错误片段，产出花屏或二次失败（v1.4.8）。
        if (RawMetadata::isRawSuffix(fi.suffix())) {
            image = extractEmbeddedJpeg(m_path, m_requestedSize, m_highRes);
            if (!image.isNull()) {
                emit decoded(m_photoId, ColorProfile::toDisplayColorSpace(image),
                             m_highRes, m_generation);
                return;
            }
        }
#ifdef Q_OS_MACOS
        // macOS：交给系统 Quick Look（ImageIO）兜底。
        // Qt 的 libjpeg 不支持 14/16 位精度 JPEG，这类文件只能靠系统解码。
        image = quickLookFallback(m_path, m_requestedSize, m_highRes);
        if (!image.isNull()) {
            emit decoded(m_photoId, ColorProfile::toDisplayColorSpace(image),
                         m_highRes, m_generation);
            return;
        }
#endif
        // 仍然失败时给出明确错误，不崩溃、不伪造图片
        emit failed(m_photoId,
                    QStringLiteral("无法解码 %1（%2）：%3")
                        .arg(fi.fileName(), fi.suffix(), decodeError),
                    m_generation);
        return;
    }

    // QImageReader 未处理 EXIF 方向时，RAW 容器（含哈苏 3FR/FFF）按头信息补正。
    // 插件已声明旋转时不能重复应用，避免双重旋转。
    if (RawMetadata::isRawSuffix(fi.suffix())
        && appliedTransform == QImageIOHandler::TransformationNone) {
        const int orientation = RawMetadata::orientation(m_path);
        if (orientation > 1) image = RawMetadata::applyOrientation(image, orientation);
    }

    if (!m_requestedSize.isEmpty() && (image.width() > m_requestedSize.width() || image.height() > m_requestedSize.height())) {
        image = image.scaled(m_requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    // 哈苏色还原的关键一步：把内嵌 ICC（Hasselblad RGB / L*RGB / ProPhoto）
    // 转换到 sRGB 再交给 QML，否则宽色域像素会被当成 sRGB 显示，颜色发灰失真。
    // 磁盘缓存与内存缓存都存转换后的 sRGB 图，原文件字节完全不动。
    emit decoded(m_photoId, ColorProfile::toDisplayColorSpace(image),
                 m_highRes, m_generation);
}

} // namespace pixora
