#pragma once

#include "PixoraTypes.h"

#include <QJsonObject>
#include <QString>

namespace pixora {

// EXIF 读取：优先使用 Exiv2（若可用），回退到 Qt QImageReader 元数据。
// 缺失的字段一律不展示，不生成虚假信息。
class ExifReader
{
public:
    struct Data {
        QString cameraMake;
        QString cameraModel;
        QString lensModel;
        QString focalLength;
        QString aperture;
        QString shutterSpeed;
        int iso = 0;
        QDateTime captured;
        bool hasGps = false;
        double latitude = 0.0;
        double longitude = 0.0;

        QJsonObject toJson() const;
    };

    static Data read(const QString &filePath);
    static bool hasExiv2();
};

} // namespace pixora
