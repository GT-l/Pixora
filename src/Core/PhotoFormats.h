#pragma once

#include <QString>
#include <QStringList>

// 照片后缀名的唯一事实来源（single source of truth）。
//
// 背景：历史上「扫描白名单」「RAW 后缀判定」「RAW 角标判定」是三份独立清单，
// 奥林巴斯 ORF 就是因为漏了一份而完全无法入库（v1.5.0 修复）。哈苏 3FR/FFF
// 与其他中画幅 RAW（IIQ / MOS / X3F 等）同样受此影响，因此把清单收敛到此处，
// 三处调用共用，避免再次出现「某厂商 RAW 根本不出现在列表里」。
//
// 注意：这里的「RAW」指的是相机 RAW 容器（信标 + CFA 数据 + 内嵌预览 JPEG），
// 不包括 Photoshop 的裸 .raw 像素流之外的通用视频 RAW。
namespace pixora {
namespace formats {

// 相机 RAW 后缀（小写）。Qt 没有通用 RAW 解码器，实际预览走内嵌 JPEG 提取。
inline const QStringList &rawSuffixes()
{
    static const QStringList list = {
        // 哈苏（3FR = 机身原始，FFF = Phocus 导入后生成）
        QStringLiteral("3fr"), QStringLiteral("fff"),
        // 通用 / Adobe
        QStringLiteral("dng"),
        // 佳能
        QStringLiteral("cr2"), QStringLiteral("cr3"), QStringLiteral("crw"),
        // 尼康
        QStringLiteral("nef"), QStringLiteral("nrw"),
        // 索尼
        QStringLiteral("arw"), QStringLiteral("srf"), QStringLiteral("sr2"),
        // 富士
        QStringLiteral("raf"),
        // 奥林巴斯 / 松下 / 徕卡
        QStringLiteral("orf"), QStringLiteral("rw2"), QStringLiteral("rwl"),
        // 宾得 / 三星 / 理光
        QStringLiteral("pef"), QStringLiteral("ptx"), QStringLiteral("srw"),
        // Phase One / Leaf / Mamiya / 柯达 / 适马 / 爱普生 / 美能达
        QStringLiteral("iiq"), QStringLiteral("cap"), QStringLiteral("eip"),
        QStringLiteral("mos"), QStringLiteral("mef"), QStringLiteral("x3f"),
        QStringLiteral("erf"), QStringLiteral("kdc"), QStringLiteral("k25"),
        QStringLiteral("dcr"), QStringLiteral("drf"), QStringLiteral("mrw"),
        QStringLiteral("mwf"), QStringLiteral("bay"), QStringLiteral("obm"),
        QStringLiteral("pxn"), QStringLiteral("gpr"), QStringLiteral("raw"),
        QStringLiteral("ari")
    };
    return list;
}

inline bool isRawSuffix(const QString &suffix)
{
    return rawSuffixes().contains(suffix.toLower());
}

inline bool isRawFormat(const QString &format)
{
    const QString s = format.toLower();
    // format 可能已经是 "DNG" 这种大写展示名，也可能是后缀本身
    return rawSuffixes().contains(s);
}

// 扫描白名单 = 常规位图 + 相机 RAW。
inline const QStringList &supportedSuffixes()
{
    static const QStringList list = []() {
        QStringList out = { QStringLiteral("jpg"), QStringLiteral("jpeg"),
            QStringLiteral("png"), QStringLiteral("heic"), QStringLiteral("heif"),
            QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("webp"),
            QStringLiteral("gif"), QStringLiteral("bmp") };
        out += rawSuffixes();
        return out;
    }();
    return list;
}

} // namespace formats
} // namespace pixora
