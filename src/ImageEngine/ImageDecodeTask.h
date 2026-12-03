#pragma once

#include "PixoraTypes.h"

#include <QImage>
#include <QRunnable>
#include <QSemaphore>
#include <QString>

namespace pixora {

// 图片解码任务：在 QThreadPool 工作线程运行，绝不阻塞 UI。
// 缩略图先生成小尺寸，避免大图全量解码。
class ImageDecodeTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    // generation 用于取消：过期任务的结果必须被丢弃，不允许覆盖当前照片
    ImageDecodeTask(QString photoId, QString path, QSize requestedSize,
                    bool highRes, quint64 generation);

    void run() override;

signals:
    void decoded(const QString &photoId, const QImage &image, bool highRes, quint64 generation);
    void failed(const QString &photoId, const QString &error, quint64 generation);

private:
    QString m_photoId;
    QString m_path;
    QSize m_requestedSize;
    bool m_highRes;
    quint64 m_generation;
};

} // namespace pixora
