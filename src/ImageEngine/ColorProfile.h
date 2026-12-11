#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

namespace pixora {

// 色彩与哈苏文件识别工具。
//
// 设计原则：
// 1. Pixora 是审阅/整理工具，不是 RAW 解码器，绝不改动用户原文件；
// 2. 哈苏「色彩」由 Phocus 的 HNCS 渲染 + 内嵌 ICC（Hasselblad RGB /
//    Hasselblad L*RGB）承载，因此解码后必须把像素从内嵌色彩空间转换到
//    sRGB 才能正确显示；导出则必须把原始字节（含 ICC、16bit 位深）原样保留；
// 3. 转换失败时明确降级，不猜测、不伪造色彩。
class ColorProfile
{
public:
    // 是否为哈苏文件：3FR / FFF 后缀，或文件头 / EXIF Make 中出现 Hasselblad。
    // 只读文件前部，不解码像素，可在扫描/导出预演中安全调用。
    static bool isHasselblad(const QString &path);

    // 读取文件内嵌 ICC profile（TIFF tag 0x8773 / JPEG APP2 ICC_PROFILE）。
    // 返回空表示没有内嵌配置（调用方按 sRGB 处理）。
    static QByteArray embeddedIcc(const QString &path);

    // ICC 里的 desc 标签文本，例如 "Hasselblad RGB" / "Hasselblad L*RGB"。
    static QString iccDescription(const QByteArray &icc);

    // 显示用：把 QImageReader 解出的像素从内嵌色彩空间转到 sRGB，
    // 并规整到 ARGB32 供 QML 显示。原文件不受影响。
    static QImage toDisplayColorSpace(QImage image);

    // 导出用：把 ICC 以 APP2/ICC_PROFILE 段插入 JPEG 字节流（紧跟 SOI）。
    // 即使 Qt 无法解析 L*RGB 的采样曲线，原始 ICC 仍会完整保留。
    // 返回 false 表示输入不是合法 JPEG 或 ICC 过大。
    static bool injectIccIntoJpeg(QByteArray &jpeg, const QByteArray &icc);

    // JPEG 导出：把 source 解码为 JPEG 字节（保留内嵌 ICC）。
    // 支持 TIFF/JPEG/PNG 等位图；RAW 源文件原样复制（不做有损转码）。
    static bool encodeJpeg(const QString &source, QByteArray &out, int quality,
                           QString *error = nullptr);
};

} // namespace pixora
