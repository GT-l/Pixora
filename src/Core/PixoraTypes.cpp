#include "PixoraTypes.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QMultiHash>
#include <QSet>

namespace pixora {

QJsonObject PhotoRecord::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    // QML 侧统一使用 photoId 作为照片标识；保留 id 兼容 C++ 读写
    o.insert(QStringLiteral("photoId"), id);
    o.insert(QStringLiteral("path"), path);
    o.insert(QStringLiteral("fileName"), fileName);
    o.insert(QStringLiteral("format"), format);
    o.insert(QStringLiteral("fileSize"), fileSize);
    o.insert(QStringLiteral("width"), width);
    o.insert(QStringLiteral("height"), height);
    o.insert(QStringLiteral("modified"), modified.toString(Qt::ISODate));
    o.insert(QStringLiteral("captured"), captured.toString(Qt::ISODate));
    o.insert(QStringLiteral("rating"), rating);
    o.insert(QStringLiteral("colorLabel"), static_cast<int>(colorLabel));
    o.insert(QStringLiteral("reviewState"), static_cast<int>(reviewState));
    o.insert(QStringLiteral("companionPath"), companionPath);
    o.insert(QStringLiteral("companionFormat"), companionFormat);
    return o;
}

PhotoRecord PhotoRecord::fromJson(const QJsonObject &o)
{
    PhotoRecord p;
    p.id = o.value(QStringLiteral("id")).toString();
    p.path = o.value(QStringLiteral("path")).toString();
    p.fileName = o.value(QStringLiteral("fileName")).toString();
    p.format = o.value(QStringLiteral("format")).toString();
    p.fileSize = static_cast<qint64>(o.value(QStringLiteral("fileSize")).toDouble());
    p.width = o.value(QStringLiteral("width")).toInt();
    p.height = o.value(QStringLiteral("height")).toInt();
    p.modified = QDateTime::fromString(o.value(QStringLiteral("modified")).toString(), Qt::ISODate);
    p.captured = QDateTime::fromString(o.value(QStringLiteral("captured")).toString(), Qt::ISODate);
    p.rating = o.value(QStringLiteral("rating")).toInt();
    p.colorLabel = static_cast<ColorLabel>(o.value(QStringLiteral("colorLabel")).toInt());
    p.reviewState = static_cast<ReviewState>(o.value(QStringLiteral("reviewState")).toInt());
    p.companionPath = o.value(QStringLiteral("companionPath")).toString();
    p.companionFormat = o.value(QStringLiteral("companionFormat")).toString();
    return p;
}

QString colorLabelName(ColorLabel label)
{
    switch (label) {
    case ColorLabel::Red:    return QStringLiteral("红色");
    case ColorLabel::Orange: return QStringLiteral("橙色");
    case ColorLabel::Yellow: return QStringLiteral("黄色");
    case ColorLabel::Green:  return QStringLiteral("绿色");
    case ColorLabel::Blue:   return QStringLiteral("蓝色");
    case ColorLabel::Purple: return QStringLiteral("紫色");
    case ColorLabel::None:
    default:                 return QStringLiteral("无标签");
    }
}

QColor colorLabelColor(ColorLabel label)
{
    switch (label) {
    case ColorLabel::Red:    return QColor(QStringLiteral("#E5484D"));
    case ColorLabel::Orange: return QColor(QStringLiteral("#F76B15"));
    case ColorLabel::Yellow: return QColor(QStringLiteral("#F5D90A"));
    case ColorLabel::Green:  return QColor(QStringLiteral("#30A46C"));
    case ColorLabel::Blue:   return QColor(QStringLiteral("#0090FF"));
    case ColorLabel::Purple: return QColor(QStringLiteral("#8E4EC6"));
    case ColorLabel::None:
    default:                 return QColor(Qt::transparent);
    }
}

QString reviewStateName(ReviewState state)
{
    switch (state) {
    case ReviewState::Kept:    return QStringLiteral("已保留");
    case ReviewState::Rejected:return QStringLiteral("已剔除");
    case ReviewState::Pending:
    default:                   return QStringLiteral("待审阅");
    }
}

QString formatFileSize(qint64 bytes)
{
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024) return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

bool isRawFormat(const QString &format)
{
    static const QSet<QString> rawFormats = {
        QStringLiteral("DNG"), QStringLiteral("CR2"), QStringLiteral("CR3"),
        QStringLiteral("NEF"), QStringLiteral("ARW"), QStringLiteral("RAF"),
        QStringLiteral("ORF"), QStringLiteral("RW2"), QStringLiteral("CRW"),
        QStringLiteral("NRW"), QStringLiteral("PEF"), QStringLiteral("SRW")
    };
    return rawFormats.contains(format.toUpper());
}

void applyPairing(QVector<PhotoRecord> &photos)
{
    // 分组键：目录 + 去扩展名的文件名（全部小写，忽略大小写差异）
    auto baseKey = [](const PhotoRecord &p) {
        QFileInfo fi(p.path);
        return QDir::cleanPath(fi.absolutePath()).toLower()
               + QLatin1Char('|')
               + fi.completeBaseName().toLower();
    };

    // JPEG 判定：显示记录优先 JPEG（可解码预览）
    auto isJpeg = [](const PhotoRecord &p) {
        const QString f = p.format.toUpper();
        return f == QStringLiteral("JPEG");
    };

    QMultiHash<QString, int> jpegIdx;   // key -> JPEG 记录下标
    QMultiHash<QString, int> rawIdx;    // key -> RAW 记录下标
    for (int i = 0; i < photos.size(); ++i) {
        const PhotoRecord &p = photos.at(i);
        if (isJpeg(p)) jpegIdx.insert(baseKey(p), i);
        else if (isRawFormat(p.format)) rawIdx.insert(baseKey(p), i);
    }

    QSet<int> removeRows;
    for (auto it = rawIdx.constBegin(); it != rawIdx.constEnd(); ++it) {
        const QString key = it.key();
        const int rawRow = it.value();
        const auto jpegs = jpegIdx.values(key);
        if (jpegs.isEmpty()) continue;
        // 一个 JPEG 只挂一个 RAW 伴生（同名同目录通常只有一份）
        const int jpegRow = jpegs.first();
        if (photos.at(jpegRow).companionPath.isEmpty()) {
            photos[jpegRow].companionPath = photos.at(rawRow).path;
            photos[jpegRow].companionFormat = photos.at(rawRow).format;
        } else {
            // 已有伴生（多 RAW 情况）：RAW 保留可见，不删除
            continue;
        }
        removeRows.insert(rawRow);
    }

    if (removeRows.isEmpty()) return;
    QVector<PhotoRecord> out;
    out.reserve(photos.size());
    for (int i = 0; i < photos.size(); ++i)
        if (!removeRows.contains(i)) out.push_back(photos.at(i));
    photos = out;
}

} // namespace pixora
