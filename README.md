# Pixora（城淵镜系列）

**跨平台专业照片管理软件（macOS + Windows）** — 以 Adobe Bridge 风格 **Review Mode（审阅模式）** 为核心的照片浏览、审阅、评级、标记、筛选与分类整理工具。「城淵镜」是系列主名，软件名仍为 Pixora；仓库名、Release 资产前缀与内部标识保持 Pixora，以保证配置路径与自动更新链稳定。

- 技术栈：C++17 / Qt 6.9.3 / Qt Quick + QML / CMake / XMP + JSON / Qt Concurrent + QThreadPool
- 仓库：<https://github.com/GT-l/Pixora>
- 下载：[Releases 最新版本](https://github.com/GT-l/Pixora/releases/latest)
- 使用说明：[`docs/使用说明.txt`](docs/使用说明.txt)
- [大图库性能审查、基准复现与会话兼容](docs/PERFORMANCE.md)

---

## 1. 下载与安装

安装包统一发布在 **[Releases](https://github.com/GT-l/Pixora/releases/latest)** 页面，每次构建同时产出以下资产：

| 平台 | 资产 | 系统要求 |
|---|---|---|
| macOS | `Pixora-<版本>-macOS-arm64.dmg` | macOS 14+，Apple Silicon |
| Windows | `Pixora-<版本>-Windows-x64-Setup.exe`（推荐）或 `Pixora-<版本>-Windows-x64.zip`（便携版） | Windows 10/11 x64 |

> 构建未做 Apple 签名与公证。macOS 首次打开若提示「无法验证开发者」，右键 → 打开即可。
>
> **请先把 Pixora 拖入「应用程序」再打开，不要直接从 DMG 运行。** 从只读 DMG 直接运行会触发 Gatekeeper 的 App Translocation（路径随机化），系统可能把每次启动当成不同位置的应用，从而反复询问文件访问权限。

### 1.1 macOS 文件访问权限说明

- 「打开文件夹」默认使用**系统原生选择器**（NSOpenPanel）。用户亲自选择目录即授予访问权，不会反复弹出 TCC 授权框。
- 「导入文件夹（输入路径）」仍可用于粘贴任意路径；若系统拒绝访问，应用会提示改用系统选择器重新授权，而不是静默显示 0 张照片。
- Info.plist 已声明桌面 / 文稿 / 下载 / 外置磁盘 / 网络磁盘的用途说明；移入废纸篓与「在访达中显示」均使用系统原生 API，不再通过 AppleScript 控制 Finder。
- 打开主目录时**不会主动枚举**桌面 / 文稿 / 下载 / iCloud Drive 等受保护子目录的照片数，避免一打开应用或导入器就连续弹出权限框。
- 由于发布包只有 ad-hoc 签名、没有 Developer ID 与公证，**重新安装构建后 macOS 仍可能要求重新确认一次权限**；安装到「应用程序」可避免路径随机化导致的重复询问。

---

## 2. 核心工作流

打开照片文件夹 → 多选照片 → 进入审阅模式 → 键盘快速切换与剔除 → 保留满意的照片 → 评级和颜色标记 → 按标记自动分类到不同文件夹。

### 2.1 审阅模式（核心功能）

- Adobe Bridge 风格**环绕式照片排列**：中央照片最大，两侧逐渐缩小，深色背景，平滑空间位移动画。
- 只创建当前照片附近的 **5 个视觉对象**，不一次性加载全部原图；相邻照片预加载。
- 顶部显示「第几张 / 共几张」进度胶囊与文件名，两侧为上一张 / 下一张。
- 键盘交互：

  | 按键 | 行为 |
  |---|---|
  | `←` / `→` | 上一张 / 下一张；到最后一张后按设置「循环」或「切换到下一个文件夹」 |
  | `↑` | 从审阅队列**剔除**当前照片（**不删除原始文件**） |
  | `↓` | **明确保留**当前照片并前进（保留与未操作是不同状态；到末尾同样按设置继续） |
  | `Enter` | 确认审阅结果 |
  | `Esc` | 退出审阅但**保留进度**，可随时恢复 |
  | `1`–`5` / `0` | 当前照片星级 / 取消评级 |
  | `H` | 隐藏/显示快捷键提示 |

- **标记方式可选**（设置 → 审阅模式，可多选）：右键菜单 / 数字键盘 / 底部工具栏。开启「底部工具栏」后，审阅界面出现 Dock 风格工作台：左侧五颗星评级，右侧六种颜色标注。
- 照片切换使用双图层交叉淡入淡出，异步解码完成后才过渡，不会闪白或硬切。
- 到达最后一个文件后不再强制停止：设置里可选「在文件中循环」（默认）或「切换到下一个文件夹」。设置入口：菜单「文件 → 设置…」或 `⌘,`。
- 审阅状态（Pending / Kept / Rejected）与星级、颜色标签**完全独立**，C++ 是唯一状态来源，QML 不维护第二套状态。
- 星级、颜色标签与审阅状态写入照片文件的 XMP；审阅会话与进度存到应用数据目录的 `state.json`。误按 Esc 不丢失审阅过程。

### 2.2 照片浏览

- 左侧文件夹树（含「最近打开」）、中间列表/缩略图视图、右侧大图预览与详细信息。
- 异步文件夹扫描（QtConcurrent），大目录不阻塞 UI。
- 支持格式：JPEG / PNG / HEIC / HEIF / TIFF / WEBP / GIF / BMP，以及 RAW：DNG / CR2 / CR3 / CRW / NEF / NRW / ARW / SRW / SRF / SR2 / RAF / ORF / RW2 / RWL / PEF / PTX，**哈苏 3FR / FFF**，Phase One IIQ / CAP / EIP，Leaf MOS，Mamiya MEF，Sigma X3F，EPSON ERF，Kodak KDC / K25 / DCR / DRF，Minolta MRW / MWF，Casio BAY，GoPro GPR 等。
- RAW 通过解析内嵌预览 JPEG 显示（按 JPEG marker 结构定位真实段边界，不裸扫结束标记），富士 RAF 另用文件头预览偏移做快速路径。统一清单在 `src/Core/PhotoFormats.h`，扫描白名单 / RAW 判定 / RAW 角标三处共用，避免再次遗漏整个厂商的格式。
- **哈苏色彩（HNCS）**：哈苏 3FR/FFF 的内嵌预览在解码时按内嵌 ICC 转到 sRGB 显示；Phocus 导出的 16bit TIFF（Hasselblad RGB / L*RGB）在审阅时同样做 ICC→sRGB 转换，颜色与 Phocus 一致。原文件的 ICC 与 16bit 位深始终不被改写。Pixora 不是 RAW 解码器，3FR/FFF 显示的是机身预览；需要完整 HNCS 渲染请在 Phocus 中导出 TIFF-16 后再导入。
- 不支持的格式显示明确错误，不崩溃、不伪造图片。

### 2.3 详细信息

右侧预览面板的「详细信息」与「拍摄参数」合并进同一滚动区域，任何窗口高度下都不会被挤没。文件信息默认只显示 6 项核心内容，点标题右侧「更多 N 项」展开其余项：

- **文件信息**：默认显示文件名 / 格式 / 尺寸 / 大小 / 修改时间 / 所在文件夹；展开后增加扩展名、像素总数、宽高比、创建 / 访问时间、文件权限、完整路径、伴生 RAW、审阅状态。
- **拍摄参数（EXIF）**：相机品牌与型号、镜头、焦距与 35mm 等效、光圈、快门、ISO、曝光补偿 / 程序 / 模式、测光、闪光灯、白平衡与光源、主体距离、数码变焦、场景类型、色彩空间、分辨率、方向、机身与镜头序列号、软件、作者、版权、图像描述、唯一 ID、拍摄 / 数字化时间、GPS 经纬度与海拔 / UTC 时间等 37 项，标签全部中文化，只输出有值的项。

### 2.4 评级、标签、筛选与整理

- 0～5 星评级、6 种颜色标签（红 / 橙 / 黄 / 绿 / 蓝 / 紫），支持单张 / 多选批量 / 审阅结束后批量。
- 组合筛选：星级、颜色以平铺开关多选，配合格式、文件名、审阅状态多条件取交集，一键清除。
- 分类整理：按星级 / 颜色标签 / 审阅结果自动建文件夹，批量复制（默认）或移动（需确认）。
- 导出：可把选中照片（未选中则用当前筛选结果）导出到指定目录。范围含哈苏文件时弹窗显示色彩提醒，可选择原格式（推荐，逐字节保留 16bit + ICC + HNCS 结果）、JPEG（嵌入原 ICC，8bit 有损）或原样复制 RAW/DNG（转换请用 Phocus）。绝不静默丢弃内嵌 ICC。
- 元数据写入：JPEG / PNG 写原文件 XMP；RAW / HEIC / **TIFF / DNG** 写同名 `.xmp` sidecar。TIFF/DNG 改用 sidecar 是为了保证哈苏 16bit / BigTIFF 原文件字节完全不变（旧版原地改 IFD 会让大 TIFF 损坏、无法打开）。
- 冲突处理：自动重命名（默认）/ 跳过 / 覆盖（二次确认）；禁止静默覆盖。
- 星级按 Adobe `xmp:Rating` 写入文件（JPEG / PNG 写原文件 XMP 段；RAW / HEIC / TIFF / DNG 写同目录 `<文件名>.xmp`，Lightroom Classic 同样读取），Lightroom Classic 与像素蛋糕可读取；颜色同时写 `xmp:Label` 与私有 `pixora:ColorIndex`，审阅状态只写私有命名空间。
- 操作历史写入应用数据目录的 `history.json`，失败原因可追溯。
- **主题色**：设置 → 外观，提供 10 个预设色与自定义 HEX 输入，保存于 `ui/accent`，全局主题 token 化。

---

## 3. 架构

```
┌─────────────────────────────────────────────────────────────┐
│  UI (QML)  —  main.qml / ReviewMode.qml / PhotoGrid / ...    │
│  只负责：展示、动画、交互、页面切换、数据绑定                   │
└────────────────────────┬────────────────────────────────────┘
                         │ AppController（唯一 C++ 门面）
┌────────────────────────▼────────────────────────────────────┐
│  Application     AppController                              │
├─────────────────────────────────────────────────────────────┤
│  FileSystem      FileScanner / FileOperations / FolderTree  │
│  ImageEngine     ImageCache / ImageDecodeTask / ExifReader  │
│  ReviewEngine    ReviewEngine（审阅状态唯一来源）             │
│  PhotoManager    PhotoLibrary / FilterModel                 │
│  Organization    Organizer                                  │
│  DataStorage     XmpMetadata / MetadataStore（XMP + JSON）  │
├─────────────────────────────────────────────────────────────┤
│  PlatformAdapter MacPlatformAdapter / WindowsPlatformAdapter │
└─────────────────────────────────────────────────────────────┘
```

完整设计见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) 与 [`docs/DATABASE.md`](docs/DATABASE.md)（文件名沿用旧称，v1.6 起已无数据库）。

---

## 4. 本地构建

前置：Qt 6.9.x（Core/Gui/Qml/Quick/Network/Sql/Concurrent/QuickControls2/ImageFormats/Svg；Sql 仅用于旧库一次性迁移）、CMake 3.21+、Ninja、C++17 编译器。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/src/Pixora          # macOS
build\src\Pixora.exe        # Windows
```

详细见 [`BUILD.md`](BUILD.md)。

---

## 5. 测试

```bash
ctest --test-dir build --output-on-failure
```

覆盖：XMP 读写与旧库迁移、星级 / 颜色 / 审阅状态持久化与恢复（含新软件改星级不被内存索引覆盖）、审阅状态机（保留/剔除/恢复/反转）、文件扫描/复制/冲突、图片解码与缓存（含 RAF/ORF/RW2 头解析与内嵌 JPEG 选段）、EXIF 解析、组合筛选、分类整理与静默覆盖防护、更新下载与本地替换。同一套测试在 macOS 与 Windows 上运行。

---

## 6. 协同处理与 RAW 支持

- **RAW 角标**：DNG/CR2/CR3/NEF/ARW/RAF/ORF/RW2 等 RAW 文件在网格右上角显示「RAW」标识。
- **协同处理**（设置中开启）：同目录同名 JPG+RAW 视为同一张照片，预览只显示 JPG，复制/移动时 RAW 自动同步；原始文件永不修改。

---

## 7. 自动更新

「关于 Pixora」对话框提供自动更新：

1. 点击 **检查更新** → 读取公开的 GitHub Releases。
2. 若有更新，点击 **立即更新** 下载当前平台的 zip 更新包并自动校验解压。下载采用 20 秒无数据超时、`readyRead` 流式写盘、最多 3 次重试与 `Range` 断点续传，失败时切换镜像，并校验 zip 魔数拒绝错误页。
3. 下载完成后按钮变为 **重启并完成更新**：应用自动退出、替换自身、重新签名并重启——全程无需手动操作。
4. 降级：不支持自动替换的环境（如开发目录运行、安装目录不可写）回退为打开安装包手动安装。
5. 只在用户主动点击时联网；不后台偷偷上传任何数据。
6. Windows 安装程序为 per-user 安装（`%LOCALAPPDATA%\Programs\Pixora`），不需要管理员权限，安装目录可写是热更新的前提。

---

## 8. 隐私与安全

- 照片索引在内存，星级 / 颜色 / 审阅状态存在照片文件的 XMP（或同名 sidecar），审阅会话与操作历史存本机 JSON；不联网、不上传。
- 不修改像素与 EXIF 拍摄参数；写入的是 XMP 元数据区。审阅剔除不删除原始文件。
- 删除走系统废纸篓 / 回收站，不永久删除。
- 冲突默认自动重命名，禁止静默覆盖。
