#include "PixoraTypes.h"

#include <QJsonArray>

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

} // namespace pixora
