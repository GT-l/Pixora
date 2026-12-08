#pragma once

#include "PixoraTypes.h"

#include <QJsonObject>
#include <QSize>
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

    // 尺寸兜底：直接从文件头解析 JPEG SOF / PNG IHDR / TIFF IFD0 / Exif IFD。
    // 红线：QImageReader::size() / read() 对 14/16 位 JPEG、缺 ImageLength 的 TIFF
    // 会失败，但文件本身完全可读；不能把这些照片的尺寸永久留在 0×0。
    // orientation 非空时同步带回 EXIF 方向（1–8），调用方负责交换宽高。
    static QSize pixelSize(const QString &filePath, int *orientation = nullptr);
    static bool hasExiv2();
};

} // namespace pixora
