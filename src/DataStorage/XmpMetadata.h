#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QString>

namespace pixora {

// 文件元数据（XMP）读写。
//
// 写入策略（用户 2026-12-09 确认）：
//   - RAW（ARW / NEF / CR2 / CR3 / RAF / ORF / RW2 / PEF / 3FR / FFF / ...）与
//     HEIC/HEIF、TIFF、DNG 等无法安全原地写入的格式 → 写同目录 <basename>.xmp sidecar。
//   - JPEG / PNG → 直接写进原文件的 XMP 块（不动像素数据）。
//   TIFF/DNG 走 sidecar 的原因：哈苏 Phocus 导出的 16bit / BigTIFF 体积巨大，
//   原地追加 IFD 会造成内存暴涨或 32 位偏移溢出，导致原文件损坏打不开。
//
// 星级遵循 Adobe 标准 xmp:Rating（0~5），Lightroom Classic 与像素蛋糕均按此读取。
// 颜色标签同时写 xmp:Label（LrC 标准枚举）与私有 pixora:ColorIndex；
// 审阅状态只写私有命名空间，避免污染其他软件。
namespace XmpMetadata {

struct Meta {
    bool found = false;
    int rating = 0;
    ColorLabel color = ColorLabel::None;
    ReviewState state = ReviewState::Pending;
};

// 兼容性判定：该格式是否写进原文件（否则写 sidecar）
bool writesEmbedded(const QString &pathOrFormat);

// sidecar 路径：DSC_1234.NEF → DSC_1234.xmp（Lightroom Classic 约定）
QString sidecarPath(const QString &imagePath);

// 读取：JPEG/PNG 优先内嵌 XMP，其余优先 sidecar
Meta read(const QString &imagePath);

// 写入：原子替换，失败不破坏原文件
Error write(const QString &imagePath, int rating, ColorLabel color, ReviewState state);

// 构造/更新 XMP packet（basePacket 为空时生成标准包；非空时只改本软件负责的属性）
QString buildPacket(int rating, ColorLabel color, ReviewState state, const QString &basePacket = QString());

// 从原始文件里提取已有 XMP packet（sidecar 或内嵌），用于保留第三方字段
QString existingPacket(const QString &imagePath);

// 测试用：从任意 XMP 文本解析本软件关心的字段
Meta parsePacket(const QString &packet);

} // namespace XmpMetadata
} // namespace pixora
