#include "ExifReader.h"

#include <QFileInfo>
#include <QImageReader>

namespace pixora {

QJsonObject ExifReader::Data::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("cameraMake"), cameraMake);
    o.insert(QStringLiteral("cameraModel"), cameraModel);
    o.insert(QStringLiteral("lensModel"), lensModel);
    o.insert(QStringLiteral("focalLength"), focalLength);
    o.insert(QStringLiteral("aperture"), aperture);
    o.insert(QStringLiteral("shutterSpeed"), shutterSpeed);
    o.insert(QStringLiteral("iso"), iso);
    if (captured.isValid()) o.insert(QStringLiteral("captured"), captured.toString(Qt::ISODate));
    o.insert(QStringLiteral("hasGps"), hasGps);
    if (hasGps) {
        o.insert(QStringLiteral("latitude"), latitude);
        o.insert(QStringLiteral("longitude"), longitude);
    }
    return o;
}

bool ExifReader::hasExiv2()
{
    // 当前构建使用 Qt 内置 ImageIO/元数据接口；Exiv2 作为可选增强，按编译期开关判定。
#ifdef PIXORA_HAS_EXIV2
    return true;
#else
    return false;
#endif
}

ExifReader::Data ExifReader::read(const QString &filePath)
{
    Data d;
    if (filePath.isEmpty()) return d;

    // QImageReader::metaData() 在 Qt6 中返回统一键名（Exif.Image.Make 等）。
    QImageReader reader(filePath);
    reader.setAutoTransform(false);   // 必须保留原始 Orientation 信息供 ImageEngine 处理
    const QVariantMap meta = reader.metaData();

    auto str = [&meta](const QString &key) {
        const QVariant v = meta.value(key);
        if (!v.isValid()) return QString();
        if (v.userType() == QMetaType::QStringList)
            return v.toStringList().value(0).trimmed();
        return v.toString().trimmed();
    };

    d.cameraMake  = str(QStringLiteral("Exif.Image.Make"));
    d.cameraModel = str(QStringLiteral("Exif.Image.Model"));
    d.lensModel   = str(QStringLiteral("Exif.Photo.LensModel"));
    if (d.lensModel.isEmpty())
        d.lensModel = str(QStringLiteral("Exif.Photo.LensSpecification"));

    const QString focal = str(QStringLiteral("Exif.Photo.FocalLength"));
    if (!focal.isEmpty()) d.focalLength = focal + QStringLiteral(" mm");
    const QString aperture = str(QStringLiteral("Exif.Photo.FNumber"));
    if (!aperture.isEmpty()) d.aperture = QStringLiteral("f/%1").arg(aperture);

    const QVariant exposureVar = meta.value(QStringLiteral("Exif.Photo.ExposureTime"));
    if (exposureVar.isValid()) {
        const double sec = exposureVar.toDouble();
        if (sec > 0 && sec < 1)
            d.shutterSpeed = QStringLiteral("1/%1 s").arg(qRound(1.0 / sec));
        else
            d.shutterSpeed = QStringLiteral("%1 s").arg(sec, 0, 'f', 1);
    }

    const QVariant isoVar = meta.value(QStringLiteral("Exif.Photo.ISOSpeedRatings"));
    if (isoVar.isValid()) d.iso = isoVar.toInt();

    const QString dateStr = str(QStringLiteral("Exif.Photo.DateTimeOriginal"));
    if (!dateStr.isEmpty())
        d.captured = QDateTime::fromString(dateStr, QStringLiteral("yyyy:MM:dd HH:mm:ss"));

    const QVariant gpsLat = meta.value(QStringLiteral("Exif.GPSInfo.GPSLatitude"));
    const QVariant gpsLon = meta.value(QStringLiteral("Exif.GPSInfo.GPSLongitude"));
    if (gpsLat.isValid() && gpsLon.isValid()) {
        d.hasGps = true;
        // Qt 已将 GPS 有理数转换为度数字符串/浮点数
        d.latitude = gpsLat.toDouble();
        d.longitude = gpsLon.toDouble();
    }
    return d;
}

} // namespace pixora
