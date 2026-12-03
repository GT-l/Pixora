#include "ImageDecodeTask.h"

#include <QFileInfo>
#include <QImageReader>

namespace pixora {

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
    if (!m_highRes && m_requestedSize.isValid() && m_requestedSize.width() > 0) {
        // 缩略图：先读取元数据进行缩放解码，避免一次性加载完整大图
        const QSize native = reader.size();
        if (native.isValid() && native.width() > m_requestedSize.width()) {
            const QSize scaled = native.scaled(m_requestedSize, Qt::KeepAspectRatio);
            reader.setScaledSize(scaled);
        }
    }

    QImage image = reader.read();
    if (image.isNull()) {
        // HEIC / RAW 等格式若 Qt 插件不支持，给出明确错误，不崩溃、不伪造图片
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
