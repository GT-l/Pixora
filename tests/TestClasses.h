#pragma once

#include <QObject>

// 所有业务类位于 pixora 命名空间；测试代码统一引入以简化书写。
#include "PixoraTypes.h"
using namespace pixora;

class TestDatabase : public QObject { Q_OBJECT private slots: void initTestCase(); void schema(); void photoCrud(); void reviewSession(); void compactProgress(); void cleanupTestCase(); };
class TestReviewEngine : public QObject { Q_OBJECT private slots: void initTestCase(); void keepAndReject(); void noPhysicalDelete(); void canReverseState(); void failedProgressWrite(); void removeProgress(); void wrapAtEnd(); void sessionPersist(); void ratingSnapshotSync(); void ratingSignalCounts(); void resumeKeepsRating(); void cleanupTestCase(); };
class TestFileSystem : public QObject { Q_OBJECT private slots: void supportedFormats(); void rawExtensionsCoverAllVendors(); void fileIdentityStable(); void scanFolder(); void latestScanWins(); void folderCounts(); void scanIncludesOlympusOrf(); void scanRecoversSizeForUnsupportedJpeg(); void copyAndConflict(); void safeOverwrite(); void sidecarExport(); void trashKeepsOriginal(); void cleanupTestCase(); };
class TestImageCache : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void decodePng(); void cacheUpgradeAndEviction(); void providerWithoutDisk();
    void memoryCache();
    void diskCache();
    void previewCacheHit();        // 预览解码后进入缓存，二次请求不再解码
    void previewSurvivesRestart(); // 磁盘预览缓存可跨实例复用
    void rawEmbeddedJpeg();        // 不支持解码的 RAW 容器：提取内嵌 JPEG
    void rawThumbnailFallsBackToLargerSegment(); // 小段损坏时缩略图须回退大段（v1.5.3 微信 RAW）
    void rafPreviewWithExifThumbnail();          // RAF 预览 JPEG 的 APP1 内含缩略图，段不能被截断（v1.5.5）
    void thumbnailFailureClearsPending(); // 缩略图解码失败必须发信号并清 pending（v1.4.9）
    void cleanupTestCase();
};
class TestPhotoManager : public QObject { Q_OBJECT private slots: void initTestCase(); void ratingPersist(); void pairTargetRating(); void colorPersist(); void asyncPersistModelFirst(); void combinedFilter(); void sortedSelection(); void reindexSelection(); void exportScope(); void selection(); void multiRatingFilter(); void multiColorFilter(); void ratingSetAndMinRatingExclusive(); void cleanupTestCase(); };
class TestOrganizer : public QObject { Q_OBJECT private slots: void initTestCase(); void previewCounts(); void copyByRating(); void conflictRename(); void noSilentOverwrite(); void exportFlattened(); void exportPairFileTarget(); void cleanupTestCase(); };
class TestUpdateChecker : public QObject { Q_OBJECT private slots: void versionCompare(); void assetSelection(); void versionCompareExtended(); void tagNormalization(); void mirrorAndZipValidation(); };
class TestPairProcessing : public QObject {
    Q_OBJECT
private slots:
    void pairsJpegWithRaw();          // 同名 JPG+RAW 配对，RAW 被吸收
    void unpairedRawStaysVisible();   // 无伴生的 RAW 保持可见
    void caseInsensitiveMatch();      // 文件名大小写不敏感配对
    void rawWithoutJpegKeepsBadge();  // RAW 格式判定
    void pairingIdempotent();         // 重复配对不产生副作用
};
class TestRawMetadata : public QObject {
    Q_OBJECT
private slots:
    void tiffOrientationAndSize();    // TIFF 系 RAW：IFD0 方向/尺寸解析
    void jpegSofFallback();           // 非 TIFF 容器：内嵌 JPEG SOF 兜底
    void orientationSwap();           // 方向 5-8 需要交换宽高
    void applyOrientationRotates();   // 按 EXIF 方向旋转/镜像
    void rawSuffix();                 // RAW 后缀判定
    void olympusOrfMagic();           // 奥林巴斯 ORF 私有 magic（IIRO/MMOR）仍能解析方向/尺寸
    void exifIfdSizeFallback();       // IFD0 只有缩略图尺寸时，取 Exif 子 IFD 的真实尺寸
};
class TestColorProfile : public QObject {
    Q_OBJECT
private slots:
    void hasselbladFormatsCovered();  // 哈苏 3FR/FFF 与其他 RAW 后缀三处清单一致
    void detectHasselbladBySuffixAndHeader();
    void iccDescriptionParsed();
    void profileRoundTrip();
    void displayConversion();      // 广色域 → sRGB 显示转换，原像素不被改写
    void jpegExportEmbedsIcc();       // JPEG 导出必须嵌入原始 ICC，否则丢哈苏色
    void tiffXmpUsesSidecar();        // TIFF 写 XMP 不修改原文件字节（BigTIFF/16bit 安全）
    void jpegXmpStillEmbedded();      // JPEG 仍写内嵌 XMP（兼容既有行为）
};
class TestExifReader : public QObject {
    Q_OBJECT
private slots:
    void asciiNoTrailingNul();        // Make/Model/Lens 的 ASCII 尾部 NUL 不得显示成乱码
    void inlineAsciiGpsRef();         // count<=4 的内联 ASCII（GPS N/S、E/W）按值读取而非当偏移
    void missingFieldsStayEmpty();    // 无 EXIF 的文件不生成虚假信息
    void pixelSizeFromHeader();       // 解码失败的文件仍能从 SOF/IFD 头拿到尺寸
};
class TestSelfUpdater : public QObject {
    Q_OBJECT
private slots:
    void macScriptGenerated();       // macOS：zip 解压 + 脚本生成 + staged app 定位
    void macScriptRejectsDmg();      // macOS：非 zip 包被拒绝
    void macScriptRejectsBadTarget(); // macOS：非 .app 目标被拒绝
    void macScriptRejectsBrokenZip(); // macOS：包内无 Pixora.app 报错
    void macScriptEscapePaths();     // macOS：路径含单引号正确转义
    void winScriptGenerated();       // Windows：zip 解压 + 脚本生成（仅 Windows 运行）
    void winScriptRejectsBadTarget(); // Windows：目标缺 Pixora.exe 报错
    void devRunNotSupported();       // 开发目录运行时热更新不可用（macOS 断言）
};
