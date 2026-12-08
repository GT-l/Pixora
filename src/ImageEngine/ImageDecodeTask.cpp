#include "ImageDecodeTask.h"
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
    if (!highRes && size.isValid() && image.width() > size.width())
        image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}
#endif

namespace {

struct JpegSegment {
    qint64 start = 0;
    qint64 length = 0;
};

// 流式扫描文件内的 JPEG 段（SOI..EOI），只按块读取，不整文件驻留内存。
// JPEG 熵编码区内 FF 后必跟 00 或 RST，因此 FFD8/FFD9 不会在扫描数据里误报。
QVector<JpegSegment> scanJpegSegments(const QString &path, qint64 maxBytes)
{
    QVector<JpegSegment> segments;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return segments;
    const qint64 limit = qMin<qint64>(file.size(), maxBytes);

    static constexpr qint64 kChunk = 4 * 1024 * 1024;
    QByteArray carry;
    qint64 base = 0;             // 本块第一个字节的绝对偏移
    bool inSegment = false;
    qint64 segStart = -1;

    while (base < limit) {
        const qint64 readLen = qMin(kChunk, limit - base);
        const QByteArray chunk = file.read(readLen);
        if (chunk.isEmpty()) break;
        const QByteArray data = carry + chunk;
        const qint64 dataBase = base - carry.size();
        for (int i = 0; i + 1 < data.size(); ++i) {
            if (quint8(data[i]) != 0xFF) continue;
            const quint8 next = quint8(data[i + 1]);
            if (next == 0xD8) {
                if (!inSegment) { inSegment = true; segStart = dataBase + i; }
            } else if (next == 0xD9) {
                if (inSegment) {
                    segments.append({ segStart, dataBase + i + 2 - segStart });
                    inSegment = false;
                }
            }
        }
        carry = data.right(2);
        base += chunk.size();
        if (carry.size() < 2) break;
    }
    return segments;
}

QImage decodeJpegBytes(QByteArray jpeg, const QSize &maxSize, bool highRes)
{
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::ReadOnly)) return QImage();
    QImageReader reader(&buffer, "jpeg");
    reader.setAutoTransform(true);   // 内嵌 JPEG 自带 EXIF 方向时同样要应用
    if (maxSize.isValid() && maxSize.width() > 0) {
        const QSize native = reader.size();
        if (native.isValid() && native.width() > maxSize.width())
            reader.setScaledSize(native.scaled(maxSize, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull()) return QImage();
    if (!highRes && maxSize.isValid() && image.width() > maxSize.width())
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

    const QVector<JpegSegment> segments = scanJpegSegments(path, fi.size());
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
    if (highRes) {
        // 预览：最大段优先，画质最好
        candidates = valid;
        std::sort(candidates.begin(), candidates.end(),
                  [](const JpegSegment &a, const JpegSegment &b) { return a.length > b.length; });
    } else {
        // 缩略图：先试 ≥48KB 中最小的一段（够清晰又不解码全尺寸预览）
        JpegSegment preferred;
        bool found = false;
        for (const JpegSegment &s : valid) {
            if (s.length < 48 * 1024) continue;
            if (!found || s.length < preferred.length) { preferred = s; found = true; }
        }
        if (found) candidates.append(preferred);
        // 再按长度降序加入其余段作为兜底：大段通常更完整、可解码
        QVector<JpegSegment> rest;
        for (const JpegSegment &s : valid) {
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
        QImage image = decodeJpegBytes(jpeg, maxSize, highRes);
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

    QImageReader reader(m_path);
    // 必须处理 EXIF Orientation：autoTransform 在解码时按方向旋转/镜像
    reader.setAutoTransform(true);
    if (m_requestedSize.isValid() && m_requestedSize.width() > 0) {
        // 缩略图 / 预览图都走「读元数据 → 缩放解码」，避免一次性解出完整大图。
        // JPEG 的 scaledSize 由 libjpeg 直接 DCT 缩放，速度远快于全尺寸解码。
        const QSize native = reader.size();
        if (native.isValid() && native.width() > m_requestedSize.width()) {
            const QSize scaled = native.scaled(m_requestedSize, Qt::KeepAspectRatio);
            reader.setScaledSize(scaled);
        }
    }

    QImage image = reader.read();
    if (image.isNull()) {
        // RAW 容器：优先提取文件内嵌的 JPEG 预览（跨平台）。
        // 普通 JPEG/PNG 解码失败（14/16 位精度、损坏、非常规色彩空间）绝不能走这条路径：
        // 对普通 JPEG 扫描 SOI/EOI 会截出错误片段，产出花屏或二次失败（v1.4.8）。
        if (RawMetadata::isRawSuffix(fi.suffix())) {
            image = extractEmbeddedJpeg(m_path, m_requestedSize, m_highRes);
            if (!image.isNull()) {
                emit decoded(m_photoId, image, m_highRes, m_generation);
                return;
            }
        }
#ifdef Q_OS_MACOS
        // macOS：交给系统 Quick Look（ImageIO）兜底。
        // Qt 的 libjpeg 不支持 14/16 位精度 JPEG，这类文件只能靠系统解码。
        image = quickLookFallback(m_path, m_requestedSize, m_highRes);
        if (!image.isNull()) {
            emit decoded(m_photoId, image, m_highRes, m_generation);
            return;
        }
#endif
        // 仍然失败时给出明确错误，不崩溃、不伪造图片
        emit failed(m_photoId,
                    QStringLiteral("无法解码 %1（%2）：%3")
                        .arg(fi.fileName(), fi.suffix(), reader.errorString()),
                    m_generation);
        return;
    }

    // 保险：RAW 容器解码成功、但插件不处理 EXIF 方向时，按容器 Orientation 手动校正。
    // 插件已声明会旋转（transformation 非 None）时不能重复应用，避免双重旋转。
    if (RawMetadata::isRawSuffix(fi.suffix())
        && reader.transformation() == QImageIOHandler::TransformationNone) {
        const int orientation = RawMetadata::orientation(m_path);
        if (orientation > 1) image = RawMetadata::applyOrientation(image, orientation);
    }

    if (!m_highRes && m_requestedSize.isValid() && image.width() > m_requestedSize.width()) {
        image = image.scaled(m_requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    emit decoded(m_photoId, image, m_highRes, m_generation);
}

} // namespace pixora
