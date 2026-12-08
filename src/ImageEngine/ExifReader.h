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
    // 所有字段都是「可直接展示的已格式化字符串」，空字符串 = 该文件没有这个信息。
    // 数值字段（ISO / 方向）保留原始值单独存放，避免中文单位混进计算路径。
    struct Data {
        // 设备
        QString cameraMake;
        QString cameraModel;
        QString lensModel;
        QString lensMake;
        QString bodySerial;
        QString lensSerial;
        QString software;
        QString artist;
        QString copyright;
        QString imageDescription;
        // 曝光
        QString focalLength;
        QString focalLength35;      // 35mm 等效焦距
        QString aperture;
        QString maxAperture;        // 镜头最大光圈（LensSpecification）
        QString shutterSpeed;
        int iso = 0;
        QString exposureBias;       // 曝光补偿，带 ±EV
        QString exposureProgram;    // 曝光程序（手动/光圈优先/…）
        QString exposureMode;       // 曝光模式
        QString meteringMode;
        QString flash;
        QString whiteBalance;
        QString lightSource;
        QString subjectDistance;
        QString digitalZoom;
        QString sceneCaptureType;
        // 图像属性
        QString colorSpace;
        QString resolution;         // X/Y 分辨率 + 单位
        QString orientation;        // 1–8，已转成中文描述
        QString digitized;          // 数字化时间
        QString uniqueId;
        // 时间 / 位置
        QDateTime captured;
        QDateTime modified;         // EXIF DateTime（0x0132）
        bool hasGps = false;
        double latitude = 0.0;
        double longitude = 0.0;
        QString gpsAltitude;
        QString gpsTimestamp;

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
