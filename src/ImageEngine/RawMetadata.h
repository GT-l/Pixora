#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QVector>

namespace pixora {

// RAW 元数据轻量解析器（不依赖第三方库）：
// - TIFF 系 RAW（DNG/CR2/NEF/ARW）：文件头即 TIFF，直接解析 IFD0；
// - CR3 / RAF：在文件前部搜索 "Exif\0\0" 后的 TIFF 块解析方向；
// - 只读文件前几 MB 的头信息，不整文件读入，扫描阶段开销可控。
//
// 已知边界（待确认）：RAF 无 EXIF 块时方向/尺寸可能取不到（返回 1 / 无效尺寸），
// 解码仍会走内嵌 JPEG 预览兜底。
class RawMetadata
{
public:
    struct QuickInfo {
        int orientation = 1;   // EXIF Orientation 1~8；解析失败为 1
        QSize pixelSize;       // IFD0 ImageWidth/Height；解析失败为无效尺寸
    };

    static bool isRawSuffix(const QString &suffix);

    // 读取文件头快速元数据（扫描阶段用：只读前 2MB）
    static QuickInfo quickInfo(const QString &path);

    // 解码阶段用：允许读前 4MB 找 Exif 块，返回 1~8
    static int orientation(const QString &path);

    // 按 EXIF Orientation 变换图像（镜像/旋转），与 QImageReader::autoTransform 语义一致
    static QImage applyOrientation(const QImage &image, int orientation);

    // 宽高是否因方向（5/6/7/8）需要交换
    static bool orientationSwapsDimensions(int orientation);
};

} // namespace pixora
