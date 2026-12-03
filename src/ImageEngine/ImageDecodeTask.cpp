#include "ImageDecodeTask.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>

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
    if (!proc.waitForFinished(12000)) {
        proc.kill();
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
#ifdef Q_OS_MACOS
        // macOS：HEIC / RAW 等格式交给系统 Quick Look，提升缩略图成功率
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

    if (!m_highRes && m_requestedSize.isValid() && image.width() > m_requestedSize.width()) {
        image = image.scaled(m_requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    emit decoded(m_photoId, image, m_highRes, m_generation);
}

} // namespace pixora
