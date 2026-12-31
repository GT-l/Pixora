#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Pixora v1.0.0 静态一致性检查。

CI 第一步运行，确保参与编译的源码就是仓库中提交的源码，
防止「绿色但什么都没测 / 构建的不是最新代码」。
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
errors: list[str] = []


def check(condition: bool, message: str) -> None:
    if not condition:
        errors.append(message)


def read(relative: str) -> str:
    path = ROOT / relative
    if not path.is_file():
        errors.append("缺少文件: " + relative)
        return ""
    return path.read_text(encoding="utf-8", errors="ignore")


def main() -> int:
    # 1. 必需的模块文件都必须在仓库中
    required_sources = [
        "src/Core/PixoraTypes.cpp",
        "src/DataStorage/Database.cpp",
        "src/DataStorage/XmpMetadata.cpp",
        "src/DataStorage/MetadataStore.cpp",
        "src/DataStorage/PhotoRepository.cpp",
        "src/DataStorage/ReviewRepository.cpp",
        "src/FileSystem/FileScanner.cpp",
        "src/FileSystem/FileOperations.cpp",
        "src/ImageEngine/ImageCache.cpp",
        "src/ImageEngine/ImageDecodeTask.cpp",
        "src/ReviewEngine/ReviewEngine.cpp",
        "src/PhotoManager/PhotoLibrary.cpp",
        "src/PhotoManager/FilterModel.cpp",
        "src/Organization/Organizer.cpp",
        "src/PlatformAdapter/PlatformAdapter.cpp",
        "src/PlatformAdapter/MacPlatformAdapter.cpp",
        "src/PlatformAdapter/WindowsPlatformAdapter.cpp",
        "src/Application/AppController.cpp",
        "src/Application/UpdateChecker.cpp",
        "src/main.cpp",
    ]
    for relative in required_sources:
        check((ROOT / relative).is_file(), "缺少源文件: " + relative)

    qml_files = [
        "qml/main.qml",
        "qml/components/ReviewMode.qml",
        "qml/components/PhotoGrid.qml",
        "qml/components/PhotoList.qml",
        "qml/components/PreviewPane.qml",
        "qml/components/FolderPanel.qml",
        "qml/components/ResultDialog.qml",
        "qml/components/OrganizeDialog.qml",
    ]
    for relative in qml_files:
        check((ROOT / relative).is_file(), "缺少 QML: " + relative)

    # 2. CMake 必须包含双平台目标与测试目标
    src_cmake = read("src/CMakeLists.txt")
    root_cmake = read("CMakeLists.txt")
    check("add_library(pixora_core STATIC" in src_cmake, "src/CMakeLists.txt 缺少 pixora_core 库")
    check("qt_add_executable(Pixora" in src_cmake, "src/CMakeLists.txt 缺少 Pixora 可执行目标")
    check("PIXORA_PLATFORM_MACOS" in src_cmake, "缺少 macOS 平台分支")
    check("PIXORA_PLATFORM_WINDOWS" in src_cmake, "缺少 Windows 平台分支")
    check("PIXORA_BUILD_TESTS" in root_cmake, "CMake 缺少测试开关")

    # 3. 审阅模式核心语义：剔除不得删除文件，C++ 是唯一状态来源
    review_cpp = read("src/ReviewEngine/ReviewEngine.cpp")
    check("persistState(currentPhotoId(), ReviewState::Rejected, next)" in review_cpp,
          "ReviewEngine 未持久化 Rejected 状态")
    check("m_queue.removeAt(row)" in review_cpp,
          "ReviewEngine 剔除后未从队列移除")
    check(not re.search(r"QFile::remove\s*\(\s*p\.path", review_cpp),
          "ReviewEngine 中存在删除原始文件的调用（禁止）")

    # 4. 文件操作不得默认静默覆盖
    file_ops = read("src/FileSystem/FileOperations.cpp")
    check("ConflictPolicy::AutoRename" in file_ops, "文件操作缺少自动重命名冲突策略")
    check("skipped:exists" in file_ops, "文件操作缺少跳过策略")

    # 5. 关于页自动更新：UpdateChecker + 平台安装 + QML 入口
    update_cpp = read("src/Application/UpdateChecker.cpp")
    check("releases/latest" in update_cpp, "UpdateChecker 未读取 GitHub Releases")
    check("prepareHotUpdate" in update_cpp, "UpdateChecker 未调用热更新准备")
    check("isNewer" in update_cpp, "UpdateChecker 缺少版本比较")
    main_qml = read("qml/main.qml")
    check("App.updater.check()" in main_qml, "关于页缺少检查更新按钮")
    check("App.updater.downloadAndInstall()" in main_qml, "关于页缺少自动更新入口")


    # 5.5 热更新：adapter 协议、UpdateChecker 流程、Windows 安装器
    adapter_h = read("src/PlatformAdapter/PlatformAdapter.h")
    check("prepareHotUpdate" in adapter_h, "PlatformAdapter 缺少 prepareHotUpdate 接口")
    check("restartToUpdate" in adapter_h, "PlatformAdapter 缺少 restartToUpdate 接口")
    update_h = read("src/Application/UpdateChecker.h")
    check("selectUpdateAsset" in update_h, "UpdateChecker 缺少资产选择（测试入口）")
    check("hotUpdateReady" in update_h, "UpdateChecker 缺少热更新就绪状态")
    update_cpp = read("src/Application/UpdateChecker.cpp")
    check("selectUpdateAsset" in update_cpp, "UpdateChecker 未实现平台 zip 优先选择")
    check("restartToUpdate" in update_cpp, "UpdateChecker 缺少重启应用更新入口")
    for platform in ("MacPlatformAdapter.cpp", "WindowsPlatformAdapter.cpp"):
        content = read("src/PlatformAdapter/" + platform)
        check("buildUpdateScript" in content, platform + " 缺少热更新脚本生成")
    installer = read("installer/pixora.iss")
    check("PrivilegesRequired=lowest" in installer,
          "安装器必须 per-user（热更新需要安装目录可写）")
    check("localappdata" in installer, "安装器未安装到用户目录")

    # 5.6 v1.3.0：RAW 角标、协同处理、系统栏适配、统一设置弹窗
    grid_qml = read("qml/components/PhotoGrid.qml")
    check('"RAW"' in grid_qml, "PhotoGrid 缺少 RAW 角标")
    types_h = read("src/Core/PixoraTypes.h")
    check("applyPairing" in types_h, "缺少协同处理配对接口")
    check("isRawFormat" in types_h, "缺少 RAW 格式判定")
    app_h = read("src/Application/AppController.h")
    check("pairProcessing" in app_h, "AppController 缺少 pairProcessing 开关")
    org_cpp = read("src/Organization/Organizer.cpp")
    check("processCompanion" in org_cpp, "Organizer 缺少伴生文件同步处理")
    check("applyDarkAppearance" in open("src/PlatformAdapter/SystemAppearance.h").read(),
          "缺少系统标题栏外观适配")
    main_cpp = read("src/main.cpp")
    check("applyDarkAppearance" in main_cpp, "main 未调用系统栏外观适配")
    main_qml = read("qml/main.qml")
    check("openTab" in main_qml, "统一设置弹窗缺少 openTab 入口")
    check("id: aboutDialog" not in main_qml, "独立关于弹窗应并入统一设置")
    check("lowResSource" in read("qml/components/CrossfadeImage.qml"),
          "CrossfadeImage 缺少低清占位")
    check("applyPairing" in open("tests/tst_pairprocessing.cpp").read(),
          "缺少协同处理测试")

    # 5.7 v1.4.0：预览图缓存/方向、右键标星、安装器覆盖升级、更新检查代理
    cache_h = read("src/ImageEngine/ImageCache.h")
    check("previewFor" in cache_h, "ImageCache 缺少预览缓存读取接口")
    cache_cpp = read("src/ImageEngine/ImageCache.cpp")
    check("previews-v2" in cache_cpp, "ImageCache 缺少磁盘预览缓存")
    check("kPreviewMaxEdge" in cache_cpp, "预览解码未限幅")
    app_cpp = read("src/Application/AppController.cpp")
    check("previewUrl" in app_cpp, "AppController 缺少 previewUrl")
    check("previewProvider" in app_cpp, "AppController 缺少 image provider")
    main_cpp = read("src/main.cpp")
    check("addImageProvider" in main_cpp, "main 未注册预览 image provider")
    check("setUseSystemConfiguration" in main_cpp, "未启用系统代理（更新检查会失败）")
    scanner = read("src/FileSystem/FileScanner.cpp")
    check("transformation" in scanner, "扫描未按 EXIF 方向校正宽高")
    preview_qml = read("qml/components/PreviewPane.qml")
    check("ratingPopup" in preview_qml, "预览面板缺少右键标星")
    check("previewUrl" in preview_qml, "预览面板未使用校准后的预览源")
    review_qml = read("qml/components/ReviewMode.qml")
    check("ratingPopup" in review_qml, "审阅模式缺少右键标星")
    iss = read("installer/pixora.iss")
    check("CloseApplications=yes" in iss, "安装器未处理运行中的旧版本（覆盖安装会失败）")
    check("[InstallDelete]" in iss, "安装器未清理旧版本残留")
    check("taskkill" in iss, "安装器未结束旧进程")
    updater = read("src/Application/UpdateChecker.cpp")
    check("singleShot" in updater, "更新检查缺少超时保护")

    # 5.8 v1.5.0：Windows 图标资源、桌面快捷方式、RAW 内嵌预览、更新兜底、弹窗主题
    # v1.6.1：.rc 改为模板生成，图标必须使用数字 ID（字符串 ID 不保证被资源管理器优先选中）
    rc_tpl = open("resources/windows/pixora.rc.in").read()
    check("\n1 ICON " in rc_tpl, "缺少 Windows 资源脚本（exe 图标未用数字 ID）")
    check("@PIXORA_RC_VERSION@" in rc_tpl, "资源版本号未由 CMake 注入（会停留在旧版本）")
    check(len(open("resources/windows/AppIcon.ico", "rb").read()) > 10000, "缺少 Windows .ico")
    src_cmake = read("src/CMakeLists.txt")
    check("pixora.rc.in" in src_cmake, "CMake 未从模板生成 Windows 资源脚本")
    iss2 = read("installer/pixora.iss")
    check("userdesktop" in iss2, "安装器未创建用户桌面快捷方式")
    check("SetupIconFile" in iss2, "安装器缺少图标")
    decode_cpp = read("src/ImageEngine/ImageDecodeTask.cpp")
    check("extractEmbeddedJpeg" in decode_cpp, "缺少 RAW 内嵌 JPEG 提取")
    updater2 = read("src/Application/UpdateChecker.cpp")
    check("tryAtomFeed" in updater2, "更新检查缺少 Atom 兜底")
    main_qml2 = read("qml/main.qml")
    check("PixoraDialogFooter" not in main_qml2, "弹窗仍保留底部按钮行组件（应只留右上角叉号）")
    check("footer:" not in main_qml2, "main.qml 弹窗仍有 footer 按钮行（应只留右上角叉号）")
    preview_qml2 = read("qml/components/PreviewPane.qml")
    check("详细信息" in preview_qml2, "预览缺少详细信息")
    check("refreshFromModel" in preview_qml2, "预览星级未与模型联动")

    # 5.9 v1.4.2：评审状态同步、审阅星标、RAW 元数据、弹窗主题、圆角图标
    check((ROOT / "src/ImageEngine/RawMetadata.h").is_file(), "缺少 RawMetadata.h")
    check((ROOT / "src/ImageEngine/RawMetadata.cpp").is_file(), "缺少 RawMetadata.cpp")
    check("applyOrientation" in read("src/ImageEngine/RawMetadata.cpp"), "RawMetadata 缺少方向应用")
    decode_cpp2 = read("src/ImageEngine/ImageDecodeTask.cpp")
    check("scanJpegSegments" in decode_cpp2, "RAW 内嵌 JPEG 未流式扫描")
    check("RawMetadata::orientation" in decode_cpp2, "RAW 解码未应用容器方向")
    check("RawMetadata::quickInfo" in read("src/FileSystem/FileScanner.cpp"), "扫描未解析 RAW 尺寸/方向")
    check("photoStateChanged" in read("src/ReviewEngine/ReviewEngine.h"), "ReviewEngine 缺少状态同步信号")
    check("applyReviewState" in read("src/PhotoManager/PhotoLibrary.cpp"), "PhotoLibrary 缺少审阅状态同步")
    check("reviewSetRating" in read("src/Application/AppController.cpp"), "AppController 缺少审阅内改星接口")
    check("pendingImageTasks" in read("src/Application/AppController.h"), "AppController 缺少解码队列进度属性")
    review_qml2 = read("qml/components/ReviewMode.qml")
    check("App.reviewSetRating" in review_qml2, "审阅模式未走统一改星链路")
    check("MultiEffect" in review_qml2, "审阅模式缺少虚化背景")
    check("photoData.rating" in review_qml2, "审阅模式缺少星级徽章")
    check("PixoraDialogHeader" in main_qml2, "弹窗缺少主题化标题栏（含关闭按钮）")
    check("rx=\"228\"" in open(ROOT / "resources/AppIcon.svg").read(), "应用图标未做圆角")
    check((ROOT / "tests/tst_rawmetadata.cpp").is_file(), "缺少 RawMetadata 测试")

    # 5.10 v1.4.3：黑边/星级下置/绑定修复/RAW 方向加固/取消选中/系统图标/筛选同步
    review_qml3 = read("qml/components/ReviewMode.qml")
    check("imgAspect" in review_qml3, "审阅卡片未按宽高比自适应（黑边）")
    check('color: "transparent"' in review_qml3, "审阅卡片仍有底色（黑边）")
    check("slotScale(slot) / 2 + 14" in review_qml3, "星级未下置到图片正下方")
    check("ratingBadgeRow" not in review_qml3, "旧的 ★+数字 角标未移除")
    pp = read("qml/components/PreviewPane.qml")
    check("viewPhoto" in pp, "PreviewPane 缺少内部同步快照")
    check("root.photo = " not in pp, "PreviewPane 仍在回写外部 photo 绑定")
    check("isSelected" in read("src/PhotoManager/PhotoLibrary.h"), "缺少 isSelected 接口")
    check("isSelected(sourceRow)" in read("qml/main.qml"), "未实现再次点击取消选中")
    check("kTagExifIfdPointer" in read("src/ImageEngine/RawMetadata.cpp"), "RAW 未解析 Exif 子 IFD 方向")
    check("TransformationNone" in read("src/ImageEngine/ImageDecodeTask.cpp"), "RAW 插件方向保险缺失")
    cache_cpp = read("src/ImageEngine/ImageCache.cpp")
    check("previews-v2" in cache_cpp and "thumbs-v2" in cache_cpp, "磁盘缓存未版本化")
    check("SystemIconProvider" in read("src/main.cpp"), "系统图标 Provider 未注册")
    check("sysicons" in read("qml/components/FolderPanel.qml"), "左侧目录未用系统图标")
    main_qml3 = read("qml/main.qml")
    check("onSortChanged" in read("qml/components/FilterBar.qml"), "排序下拉框缺少双向同步")
    check("PIXORA_VERSION: 1.7.2" in read(".github/workflows/build.yml"), "workflow 版本未升到 1.7.2")
    check("VERSION 1.7.2" in read("CMakeLists.txt"), "CMakeLists 版本未升到 1.7.2")

    # 5.11 v1.4.4：星标刷新根治 / 先立后破动效 / 更新检查加固 / 落库异步化
    re_cpp = read("src/ReviewEngine/ReviewEngine.cpp")
    check("currentAffected) emit cursorChanged" in re_cpp, "改当前照片星级未补发 cursorChanged")
    check("星标刷新链路" in read("src/ReviewEngine/ReviewEngine.h"), "ReviewEngine.h 缺少星标刷新链路注释")
    check("App.review.currentPhoto" in review_qml3, "ReviewMode 中心槽位未绑定 currentPhoto 快照")
    check("oldFrameVisible" in read("qml/components/CrossfadeImage.qml"), "CrossfadeImage 缺少旧帧可见性标记（先立后破）")
    check("fastNav" in review_qml3, "ReviewMode 缺少快速连按降速机制")
    check("onRatingsVersionChanged" in pp, "PreviewPane 未联动 ratingsVersion")
    check("normalizeTagVersion" in read("src/Application/UpdateChecker.cpp"), "UpdateChecker 缺少版本规范化")
    check("fileMessageHandler" in read("src/main.cpp"), "main.cpp 缺少日志落盘消息处理器")
    check("QtConcurrent::run" in read("src/PhotoManager/PhotoLibrary.cpp"), "评级/颜色落库未移出 GUI 线程")
    check("migrateLegacyAndCleanup" in read("src/DataStorage/MetadataStore.cpp"),
          "缺少旧数据库一次性迁移与清理（v1.6 去数据库）")

    # 5.12 v1.4.6：回退重复工具栏 / 保留 v1.4.5 网格星级快照与 EXIF ASCII 去 NUL
    main_qml5 = read("qml/main.qml")
    check("ToolBarButton" not in main_qml5, "main.qml 残留 v1.4.5 重复工具栏组件")
    check("顶部工具栏" not in main_qml5, "main.qml 残留 v1.4.5 重复工具栏注释")
    check("筛选栏" in main_qml5 and "打开文件夹" in main_qml5, "单行筛选栏缺失")
    check("cardRating" in read("qml/components/PhotoGrid.qml"), "PhotoGrid 星级快照缺失")
    check("rowRating" in read("qml/components/PhotoList.qml"), "PhotoList 星级快照缺失")
    check("index < model.rating" not in read("qml/components/PhotoGrid.qml"), "PhotoGrid 仍用被遮蔽的 model.rating")
    check("index < model.rating" not in read("qml/components/PhotoList.qml"), "PhotoList 仍用被遮蔽的 model.rating")
    exif_cpp = read("src/ImageEngine/ExifReader.cpp")
    check("raw.indexOf('\\0')" in exif_cpp, "EXIF ASCII 未截断尾部 NUL")
    check("count <= 4" in exif_cpp, "EXIF 内联 ASCII 未正确处理")
    # 5.13 v1.4.7：macOS 菜单栏必须在窗口内（禁用 Qt 6.8+ 原生菜单栏）
    main_cpp = read("src/main.cpp")
    check("AA_DontUseNativeMenuBar" in main_cpp, "main.cpp 未禁用原生菜单栏（macOS 窗口内无菜单栏）")
    check("AA_DontUseNativeMenuWindows" in main_cpp, "main.cpp 未禁用原生菜单窗口（下拉菜单样式不一致）")
    check(main_cpp.index("AA_DontUseNativeMenuBar") < main_cpp.index("QGuiApplication app("),
          "菜单属性必须在 QGuiApplication 构造前设置")
    check(all(t in main_qml5 for t in ('qsTr("文件")', 'qsTr("审阅")', 'qsTr("整理")', 'qsTr("帮助")')),
          "窗口内菜单栏缺少 文件/审阅/整理/帮助")

    check("asciiNoTrailingNul" in read("tests/tst_exifreader.cpp"), "缺少 EXIF 去 NUL 测试用例")
    check("inlineAsciiGpsRef" in read("tests/tst_exifreader.cpp"), "缺少内联 ASCII GPS 测试用例")
    check("tst_exifreader.cpp" in read("tests/CMakeLists.txt"), "EXIF 测试未注册到 CMake")

    # 5.14 v1.4.8：弹窗去底部按钮行 / 重置筛选 / 评级颜色菜单深色 / 空文件与非常规 JPEG / 预览信息加固
    result_qml = read("qml/components/ResultDialog.qml")
    organize_qml = read("qml/components/OrganizeDialog.qml")
    check("footer:" not in result_qml, "ResultDialog 仍保留底部按钮行")
    check("SubDialogHeader" in organize_qml, "OrganizeDialog 子弹窗缺少右上角叉号标题栏")
    check('text: qsTr("取消")' not in organize_qml, "OrganizeDialog 仍保留底部「取消」按钮")
    main_qml6 = read("qml/main.qml")
    check("重置筛选" in main_qml6, "筛选栏缺少「重置筛选」按钮")
    check("hasAnythingToReset" in read("qml/components/FilterBar.qml"), "重置按钮缺少可重置状态判定")
    check("PixoraColorMenuItem" in main_qml6, "颜色菜单缺少深色主题菜单项")
    check("id: ratingMenu" in main_qml6 and "PixoraMenu {" in main_qml6, "评级菜单未使用深色 PixoraMenu")
    scanner_cpp = read("src/FileSystem/FileScanner.cpp")
    check("emptyFilesSkipped" in read("src/FileSystem/FileScanner.h"), "扫描器缺少空文件跳过信号")
    check("fi.size() <= 0" in scanner_cpp, "扫描器未跳过 0 字节空文件")
    check("m_skippedEmptyFiles" in read("src/Application/AppController.h"), "AppController 未记录空文件跳过数")
    decode_cpp3 = read("src/ImageEngine/ImageDecodeTask.cpp")
    check("isRawSuffix(fi.suffix())" in decode_cpp3, "非 RAW 文件仍会误走内嵌 JPEG 提取")
    check("proc.waitForFinished(3000)" in decode_cpp3, "Quick Look 兜底进程未被等待退出")
    check("isRawFormat" in read("qml/components/PixoraTheme.qml"), "主题缺少 RAW 判定函数")
    check("RAW 预览生成中" in read("qml/components/PhotoGrid.qml"), "网格缺少 RAW 缩略图生成中提示")
    pp2 = read("qml/components/PreviewPane.qml")
    check("Layout.minimumHeight: implicitHeight" in pp2, "预览信息区未防止被布局挤压")
    check("无法解析" in pp2, "预览缺少无法解析状态提示")

    # 5.15 v1.4.9：缩略图失败可重试 / 不直读原文件 / provider 空图 / 尺寸兜底
    cache_cpp = read("src/ImageEngine/ImageCache.cpp")
    check("m_generations.value(previewKey, 0) == generation" in cache_cpp
          and "m_generations.value(photoId, 0) == generation" in cache_cpp,
          "onFailed 仍硬编码 full: key，缩略图失败会永久卡死 pending")
    check("App.imageUrl" not in read("qml/components/PhotoGrid.qml"),
          "网格仍直读原文件，绕过 qlmanage 兜底")
    check("App.imageUrl" not in read("qml/components/PhotoList.qml"),
          "列表仍直读原文件，绕过 qlmanage 兜底")
    check("App.imageUrl" not in read("qml/components/ReviewMode.qml"),
          "审阅侧面槽位仍直读原文件")
    provider_h = read("src/ImageEngine/PreviewImageProvider.h")
    check("Format_ARGB32_Premultiplied" not in provider_h,
          "provider 仍返回 1x1 透明图，屏蔽 QML 的错误/兜底判定")
    check("probe.read()" in scanner_cpp, "扫描器缺少 size() 失败时的 read() 尺寸兜底")

    # 5.16 v1.5.0：ORF 支持 / 星级颜色平铺多选 / 导出 / 最近打开 / 中性灰阶主题
    # --- RAW 白名单三处一致：少一处 = 该厂商 RAW 根本不入库 ---
    # v1.7：后缀清单收敛到 PhotoFormats.h，FileScanner 只做转发。
    formats_h = read("src/Core/PhotoFormats.h")
    scanner_ext = formats_h[formats_h.index("rawSuffixes"):]
    scanner_ext = scanner_ext[:scanner_ext.index("return list;")]
    check("formats::supportedSuffixes()" in scanner_cpp, "FileScanner 未使用统一格式清单")
    for raw_ext in ("orf", "rw2", "pef", "srw", "crw", "nrw",
                    "3fr", "fff", "iiq", "mos", "x3f", "erf", "mef", "rwl"):
        check('"%s"' % raw_ext in scanner_ext, "格式清单缺少 RAW 后缀 %s" % raw_ext)
    raw_cpp = read("src/ImageEngine/RawMetadata.cpp")
    check("0x4F52" in raw_cpp and "IIRO" in raw_cpp, "RawMetadata 未识别 ORF 私有 magic（IIRO/MMOR 读出 0x4F52）")
    check("0x0055" in raw_cpp, "RawMetadata 未识别 RW2 私有 magic（IIU\\0）")
    check("kTagExifImageWidth" in raw_cpp or "0xA002" in raw_cpp, "RAW 缺少 Exif 子 IFD 尺寸兜底")
    check("rawExtensionsCoverAllVendors" in read("tests/tst_filesystem.cpp"),
          "缺少 RAW 后缀全覆盖测试")
    check("scanIncludesOlympusOrf" in read("tests/tst_filesystem.cpp"),
          "缺少 ORF 扫描入库测试")

    # --- 星级/颜色精确多选 + 平铺 toggle（不再用下拉框） ---
    filter_h = read("src/PhotoManager/FilterModel.h")
    check("QSet<int> m_ratings" in filter_h, "FilterModel 缺少星级精确多选集合")
    check("QSet<int> m_colorLabels" in filter_h, "FilterModel 缺少颜色精确多选集合")
    check("toggleRating" in filter_h and "hasRating" in filter_h, "缺少星级 toggle 接口")
    check("toggleColorLabel" in filter_h and "hasColorLabel" in filter_h, "缺少颜色 toggle 接口")
    filter_cpp = read("src/PhotoManager/FilterModel.cpp")
    check("m_ratings.contains(src->data(idx, PhotoLibrary::RatingRole)" in filter_cpp, "星级筛选未按集合精确匹配（仍是最低星级语义）")
    check("m_colorLabels.contains(src->data(idx, PhotoLibrary::ColorRole)" in filter_cpp, "颜色筛选未按集合精确匹配")
    filterbar_qml = read("qml/components/FilterBar.qml")
    check("toggleRating" in filterbar_qml, "筛选栏未平铺星级 toggle")
    check("toggleColorLabel" in filterbar_qml, "筛选栏未平铺颜色 toggle")
    check("未评级" in filterbar_qml, "筛选栏缺少「未评级」档")
    # 反向断言：星级/颜色不得退回下拉框。FilterBar 内只允许排序使用 PixoraComboBox。
    check(filterbar_qml.count("PixoraComboBox") == 1,
          "筛选栏下拉框数量异常（星级/颜色应平铺，仅排序保留 pop-up）")
    check("multiRatingFilter" in read("tests/tst_photomanager.cpp"), "缺少星级多选回归测试")
    check("multiColorFilter" in read("tests/tst_photomanager.cpp"), "缺少颜色多选回归测试")
    check("ratingSetAndMinRatingExclusive" in read("tests/tst_photomanager.cpp"),
          "缺少「精确集合与最低星级互斥」测试")

    # --- 导出：独立入口 + 不建分类子目录 + 数据源回退到筛选结果 ---
    check("exportTo" in read("src/Organization/Organizer.h"), "Organizer 缺少 exportTo")
    app_h = read("src/Application/AppController.h")
    check("exportPhotos" in app_h, "AppController 缺少 exportPhotos")
    check("exportPreview" in app_h, "AppController 缺少 exportPreview（导出前预检）")
    app_cpp = read("src/Application/AppController.cpp")
    check("Organizer::exportTo" in app_cpp or "exportTo(" in app_cpp, "AppController 未接 Organizer::exportTo")
    check("exportFlattened" in read("tests/tst_organizer.cpp"), "缺少导出扁平化（不建子目录）测试")
    main_qml7 = read("qml/main.qml")
    check("ExportDialog" in main_qml7, "main.qml 缺少导出弹窗")
    check("导出" in main_qml7, "main.qml 缺少导出入口")
    check((ROOT / "qml/components/ExportDialog.qml").is_file(), "缺少 ExportDialog.qml")

    # --- 最近打开：QSettings 持久化 + 侧栏顶部「最近」分组 ---
    check("recentFolders" in app_h, "AppController 缺少 recentFolders")
    check("history/recentFolders" in app_cpp, "最近打开未持久化到 QSettings")
    folder_qml = read("qml/components/FolderPanel.qml")
    check("recentFolders" in folder_qml, "侧栏未展示最近打开记录")
    check("最近" in folder_qml, "侧栏缺少「最近」分组标题")

    # --- 主题：中性灰阶、无渐变、旧蓝紫 token 已清除 ---
    theme_qml = read("qml/components/PixoraTheme.qml")
    check("textMuted" in theme_qml and "#8A8A90" in theme_qml,
          "主题 textMuted 未修正到对比度达标值")
    check("accentHover" in theme_qml, "主题缺少 accentHover")
    for old in ("#6C8CFF", "#0D0F14", "#141821", "#96A2B8", "#667187", "#22D3EE"):
        check(old.lower() not in main_qml7.lower(), "main.qml 残留旧蓝紫配色 %s" % old)
    check("Gradient {" not in main_qml7, "main.qml 仍有渐变（应统一纯色）")
    check("PixoraGlyph" in read("qml/components/PixoraGlyph.qml") or
          (ROOT / "qml/components/PixoraGlyph.qml").is_file(), "缺少矢量图标组件")
    check("Icons" not in filterbar_qml.split("PixoraIcons")[0].replace("PixoraIcons", ""),
          "QML 属性名不能大写开头（Icons → icons）")
    check('alias="qml/components/FilterBar.qml"' in read("pixora.qrc"), "FilterBar.qml 未注册到 qrc")
    check('alias="qml/components/ExportDialog.qml"' in read("pixora.qrc"), "ExportDialog.qml 未注册到 qrc")
    check('alias="qml/components/PixoraGlyph.qml"' in read("pixora.qrc"), "PixoraGlyph.qml 未注册到 qrc")

    # 5.17 v1.5.4：审阅标记方式多选 + 底部工作台 + 图片信息兜底 + 覆盖层事件隔离
    verify_app_h = read("src/Application/AppController.h")
    verify_app_cpp = read("src/Application/AppController.cpp")
    check("reviewMarkMethods" in verify_app_h, "AppController 缺少 reviewMarkMethods 多选设置")
    check("toggleReviewMarkMethod" in verify_app_h, "缺少标记方式切换接口")
    check("review/markMethods" in verify_app_cpp, "标记方式未持久化到 QSettings")
    verify_main = read("qml/main.qml")
    check("标记方式（可多选）" in verify_main, "设置-审阅模式页缺少标记方式多选")
    check('"bottomBar"' in verify_main, "设置页缺少底部工具栏选项")
    check("visible: !App.review.active" in verify_main,
          "审阅模式未隐藏窗口内菜单栏（Windows 左上角仍可触发打开文件夹）")
    check("acceptedButtons: Qt.AllButtons" in verify_main,
          "审阅覆盖层未吞掉鼠标事件，底层按钮 ToolTip 会穿透")
    verify_review = read("qml/components/ReviewMode.qml")
    check("markByRightClick" in verify_review and "markByNumberPad" in verify_review,
          "审阅模式未按设置项启用右键/数字键盘标记")
    check("ReviewMarkDock" in verify_review and "markByBottomBar" in verify_review,
          "审阅模式缺少底部工作台开关")
    check('alias="qml/components/ReviewMarkDock.qml"' in read("pixora.qrc"),
          "ReviewMarkDock.qml 未注册到 qrc")
    verify_dock = read("qml/components/ReviewMarkDock.qml")
    check("App.review.currentPhoto" in verify_dock, "底部工作台未绑定 NOTIFY 驱动的当前照片")
    check("PixoraGlyph" in verify_dock and "labelColors" in verify_dock,
          "底部工作台缺少矢量星标或颜色标签")
    check("App.imageUrl" not in verify_dock, "底部工作台禁止直读原文件")
    check("naturalWidth: 600" in verify_dock,
          "底部工作台内容宽度未算清（旧 520 导致组件溢出）")
    check("fitScale" in verify_dock and "scale: dock.fitScale" in verify_dock,
          "底部工作台窄窗口未做等比缩放，内部组件仍会越界")
    # RAW 缩略图红线：内嵌段全部 <48KB 时不能退回最小段导致黑屏
    verify_decode = read("src/ImageEngine/ImageDecodeTask.cpp")
    check("candidates" in verify_decode and "std::sort" in verify_decode,
          "RAW 缩略图未改为按优先级逐个试解码")
    check("rawThumbnailFallsBackToLargerSegment" in read("tests/tst_imagecache.cpp"),
          "缺少微信转码 RAW 缩略图回退回归测试")
    # 图片信息红线：尺寸永不能因为 Qt 解码器不支持而永久留 0
    verify_exif = read("src/ImageEngine/ExifReader.cpp")
    check("pixelSize(" in read("src/ImageEngine/ExifReader.h"), "ExifReader 缺少文件头尺寸兜底")
    check("jpegSofSize" in verify_exif and "kTagExifImageWidth" in verify_exif,
          "尺寸兜底未覆盖 JPEG SOF / Exif IFD")
    check("ExifReader::pixelSize" in scanner_cpp, "扫描器未接文件头尺寸兜底")
    check("setPixelSize" in read("src/DataStorage/PhotoRepository.cpp"), "缺少尺寸回填持久化")
    check("applyPixelSize" in read("src/PhotoManager/PhotoLibrary.cpp"), "缺少尺寸回填模型刷新")
    check("ExifReader::pixelSize" in verify_app_cpp, "预览请求未修复旧库 0×0 尺寸")
    check("scanRecoversSizeForUnsupportedJpeg" in read("tests/tst_filesystem.cpp"),
          "缺少非常规精度 JPEG 尺寸回归测试")
    check("pixelSizeFromHeader" in read("tests/tst_exifreader.cpp"),
          "缺少 EXIF 文件头尺寸兜底测试")

    # 5.19 v1.5.5：RAF 段边界按 marker 结构解析 + 进度胶囊布局 + 信息完整展示
    check("jpegExtentAt" in verify_decode and "ByteCursor" in verify_decode,
          "RAW 段边界未按 JPEG marker 结构解析（RAF 会被 EXIF 缩略图的 EOI 截断）")
    check('indexOf("\\xFF\\xD9"' not in verify_decode,
          "ImageDecodeTask 仍在裸扫 FF D9，APP1 内嵌缩略图会导致段被截断")
    check("rafPreviewRange" in read("src/ImageEngine/RawMetadata.h"),
          "RawMetadata 缺少 RAF 预览段解析（头内 84/88 偏移）")
    check("RawMetadata::rafPreviewRange" in verify_decode,
          "ImageDecodeTask 未使用 RAF 头声明的预览段")
    check('indexOf("\\xFF\\xD9", soi' not in read("src/ImageEngine/RawMetadata.cpp"),
          "RawMetadata 仍在裸扫 FF D9，RAF/DNG 尺寸兜底会被缩略图截断")
    check("rafPreviewWithExifThumbnail" in read("tests/tst_imagecache.cpp"),
          "缺少 RAF 内嵌 EXIF 缩略图回归测试")
    verify_review_bar = read("qml/components/ReviewMode.qml")
    check("Layout.preferredWidth: positionLabel.implicitWidth" in verify_review_bar,
          "审阅进度胶囊未设置 Layout.preferredWidth（RowLayout 会按 0 宽排版，文字溢出）")
    check("width: positionLabel.implicitWidth + 16" not in verify_review_bar,
          "审阅进度胶囊仍用 width 而非 Layout.preferredWidth")
    check("Layout.minimumWidth: 0" in verify_review_bar,
          "审阅文件名未允许压缩，胶囊与文件名会互相覆盖")
    verify_preview = read("qml/components/PreviewPane.qml")
    check("detailRows" in verify_preview and "exifRows" in verify_preview,
          "预览面板未按行模型展示文件信息/EXIF（信息项写死会漏字段）")
    check("App.fileInfo(" in verify_preview, "预览面板未使用文件级详细信息接口")
    check("fileInfo" in read("src/Application/AppController.h"),
          "AppController 缺少 fileInfo 文件级信息接口")
    check("formatMegapixels" in verify_preview and "aspectRatio" in verify_preview,
          "预览面板缺少像素总数/宽高比")
    check("此文件不含可读的 EXIF 拍摄参数" in verify_preview,
          "缺少无 EXIF 时的明确提示")

    # 5.20 v1.6.0：去数据库 + XMP 星级 + 更新下载根治 + 主题色 + 城淵镜标识
    xmp_cpp = read("src/DataStorage/XmpMetadata.cpp")
    check("xmp:Rating" in xmp_cpp, "星级未写 Adobe 标准 xmp:Rating（LrC / 像素蛋糕不认）")
    check("writesEmbedded" in xmp_cpp and "sidecarPath" in xmp_cpp,
          "RAW sidecar / JPG-DNG 内嵌的双写策略缺失")
    check("writeTiff" in xmp_cpp and "0x02BC" in xmp_cpp, "DNG/TIFF 未写入 IFD0 XMP 标签")
    for repo in ("PhotoRepository.cpp", "ReviewRepository.cpp", "OperationRepository.cpp"):
        check("QSqlDatabase" not in read("src/DataStorage/" + repo),
              repo + " 仍在直接使用数据库（v1.6 必须无库）")
    check("state.json" in read("src/DataStorage/MetadataStore.cpp"), "审阅会话/历史未落 JSON")
    check("PixoraUpdates" in read("src/DataStorage/MetadataStore.cpp"), "更新半成品清理缺失")
    updater_cpp = read("src/Application/UpdateChecker.cpp")
    check("readyRead" in updater_cpp and "Range" in updater_cpp,
          "更新下载未做流式落盘/断点续传（会再次卡死或从头重下）")
    check("looksLikeZip" in updater_cpp and "kStallTimeoutMs" in updater_cpp,
          "更新下载缺少 zip 校验或 20s 无数据超时")
    check("applyMirror" in updater_cpp, "更新下载缺少镜像兜底")
    check("themeAccent" in read("src/Application/AppController.cpp")
          and "ui/accent" in read("src/Application/AppController.cpp"),
          "主题色未持久化到 QSettings")
    theme_qml = read("qml/components/PixoraTheme.qml")
    check("App.themeAccent" in theme_qml and "onAccent" in theme_qml,
          "主题色未从 App 统一下发或缺少对比度文字色")
    check("// ---------- 外观 ----------" in read("qml/main.qml"), "设置页缺少外观 tab")
    # v1.6.1：城淵镜是「系列主名」，软件名仍是 Pixora —— 两者不能混用
    check("BrandMark.png" in read("qml/main.qml"), "品牌标识未落地到关于页")
    check("城淵镜系列" in read("qml/main.qml"), "设置/关于页缺少系列主名")
    check('MACOSX_BUNDLE_DISPLAY_NAME "Pixora"' in read("src/CMakeLists.txt"),
          "macOS bundle 显示名被改成系列名（软件名必须是 Pixora）")
    check('#define MyAppName "Pixora"' in read("installer/pixora.iss"),
          "Windows 安装器显示名被改成系列名（软件名必须是 Pixora）")

    # 5.21 v1.6.1：网格自适应列数 + 选中不裁切 + 图标更新链路 + 信息区折叠
    grid_qml = read("qml/components/PhotoGrid.qml")
    check("readonly property int columns" in grid_qml and "colWidth" in grid_qml,
          "照片网格未按可用宽度等分列宽（右侧会留白、窗口变宽不增列）")
    check("height: width" in grid_qml, "缩略图未按卡片内心宽取正方形（选中时右侧会被裁）")
    check("scale: cell.hovering" not in grid_qml,
          "卡片 hover 仍在放大（会越出单元格被 clip 切掉右边框）")
    prev_qml_fields = read("qml/components/PreviewPane.qml")
    check("detailExpanded" in prev_qml_fields and "detailExtraCount" in prev_qml_fields,
          "详细信息未做「核心项 + 折叠项」分层（16 行全铺开看着像排版坏了）")
    win_adapter = read("src/PlatformAdapter/WindowsPlatformAdapter.cpp")
    check("ie4uinit" in win_adapter, "Windows 覆盖更新后未刷新图标缓存（快捷方式/任务栏仍是旧图标）")
    mac_adapter = read("src/PlatformAdapter/MacPlatformAdapter.cpp")
    check("lsregister" in mac_adapter, "macOS 覆盖更新后未重新登记 bundle（Dock/Finder 仍是旧图标）")

    # 5.22 v1.6.2：设置弹窗内容区高度上限 + 协同处理页禁止大卡片堆叠
    # 弹窗固定 800x580，内容区实测 526px；协同处理页曾因追加三张 62px 卡片涨到 602px，
    # 而 StackLayout 不滚动、无 clip，底部提示条直接画到弹窗边界外面。
    settings_qml = read("qml/main.qml")
    check("contentWidth: detailScroll.availableWidth" in read("qml/components/PreviewPane.qml")
          and "width: detailScroll.availableWidth" in read("qml/components/PreviewPane.qml"),
          "预览信息区宽度又回到与 contentItem 循环绑定（值列会被压到逐字换行）")
    stack_block = settings_qml.split("currentIndex: settingsDialog.activeTab")[1][:200]
    check("clip: true" in stack_block,
          "设置页 StackLayout 未设 clip（任一页超高时会画到弹窗边界外）")
    check("segmentItem" in settings_qml and "Layout.preferredHeight: 32" in settings_qml,
          "协同处理页的「星标 / 导出作用文件」未使用一行紧凑分段控件（大卡片会把整页撑出弹窗）")

    # 5.23 v1.7.0：哈苏 TIFF 完整保色 + 格式清单唯一化 + 导出格式提醒
    color_h = read("src/ImageEngine/ColorProfile.h")
    color_cpp = read("src/ImageEngine/ColorProfile.cpp")
    check("embeddedIcc" in color_h and "toDisplayColorSpace" in color_h
          and "injectIccIntoJpeg" in color_h, "缺少 ICC 读取/显示转换/导出注入接口")
    check("0x8773" in color_cpp and "ICC_PROFILE" in color_cpp,
          "ICC 提取未覆盖 TIFF tag 0x8773 / JPEG APP2")
    decode_cpp4 = read("src/ImageEngine/ImageDecodeTask.cpp")
    check("readImageWithScaleFallback" in decode_cpp4
          and "ColorProfile::toDisplayColorSpace" in decode_cpp4,
          "TIFF 缩放解码无兜底，或显示前未转换内嵌色彩空间")
    xmp_cpp2 = read("src/DataStorage/XmpMetadata.cpp")
    check('QStringLiteral("PNG") }' in xmp_cpp2 and "改为 sidecar" in xmp_cpp2,
          "TIFF/DNG 仍原地写 XMP（哈苏 16bit/BigTIFF 会被写坏）")
    check("QFileInfo(pathOrFormat).suffix()" in xmp_cpp2,
          "writesEmbedded 仍按整条路径比较（JPEG 内嵌 XMP 实际失效）")
    export_qml = read("qml/components/ExportDialog.qml")
    check("hasselbladCount" in export_qml and "formatMode" in export_qml,
          "导出弹窗缺少哈苏色彩提醒与格式选择")
    check("formatMode" in read("src/Application/AppController.h")
          and "hasselbladCount" in app_cpp, "导出预检/执行未接入格式选择")
    check("tst_colorprofile.cpp" in read("tests/CMakeLists.txt"), "缺少哈苏色彩回归测试")

    # 6. 工作流必须双平台构建并发版
    workflow = read(".github/workflows/build.yml")
    check("runs-on: macos-" in workflow, "工作流缺少 macOS 构建")
    check("runs-on: windows-2022" in workflow, "工作流缺少 Windows 构建")
    check("softprops/action-gh-release@v2" in workflow, "工作流缺少 GitHub Release 步骤")
    check("macOS-arm64.dmg" in workflow, "工作流缺少 macOS 产物")
    check("Windows-x64.zip" in workflow, "工作流缺少 Windows 产物")
    check("macOS-arm64.zip" in workflow, "工作流缺少 macOS zip（热更新源）")
    check("innosetup" in workflow, "工作流缺少 Inno Setup 安装器构建")
    check("Setup.exe" in workflow, "工作流缺少安装器资产上传")

    # 7. QML 不得直接访问数据库或维护第二套审阅状态
    for relative in qml_files:
        content = read(relative)
        check("QSqlDatabase" not in content, relative + " 中禁止直接访问数据库")
        check("PRAGMA" not in content, relative + " 中禁止拼接 SQL")

    if errors:
        print("STATIC VERIFY FAILED (%d):" % len(errors))
        for item in errors:
            print("  -", item)
        return 1

    cpp_count = len(list((ROOT / "src").rglob("*.cpp")))
    qml_count = len(list((ROOT / "qml").rglob("*.qml")))
    print("STATIC VERIFY OK: %d cpp sources, %d qml files, dual-platform release workflow present"
          % (cpp_count, qml_count))
    return 0


if __name__ == "__main__":
    sys.exit(main())
