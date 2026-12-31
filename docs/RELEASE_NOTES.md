# 城淵镜（Pixora）发版说明

---

## v1.7.3

- 加快长队列审阅恢复，改善快速切图时的预览加载。支持选中多张照片后用数字键批量打星。
- 修复重启恢复后再次评级未写入 JPEG 的问题。标记和位置一起保存，写入失败时阻止转移照片。
- 修复 BigTIFF 目录读取和 JPEG 分段 ICC 配置截断，保护 XMP 符号链接指向的文件，限制缓存清理范围。

## v1.7.2（2026-12-29）

- 大图库切换文件夹时，后台读取评级和统计照片数量。快速切换时忽略旧目录的扫描结果。
- 加快照片定位和筛选，刷新后保留仍在图库中的选中照片。
- 合并重复缩略图请求，改善竖拍照片缩放和切换大图时的清晰度，减少无关预览刷新。缩略图与预览共用磁盘缓存预算。
- 审阅时只保存精简进度，确认时跳过已同步的照片。保存失败会显示提示。可读取旧版会话，若需降级，请先在新版确认当前审阅。

Windows x64 可选安装程序或便携 ZIP。macOS Apple 芯片可选 DMG 或 ZIP，应用采用临时签名，未经 Apple 公证。

---

## v1.7.1（2026-12-24）

- 修复筛选后全选包含隐藏照片的问题。Shift 连选和审阅按当前显示顺序执行，排序支持文件名、大小、修改时间、像素面积、星级和拍摄时间。
- 恢复审阅时跳过已剔除的照片。结果页仅选中本轮对应照片，继续审阅时从本轮剩余照片开始。
- 修正导出和分类整理的跳过与自动重命名选项。覆盖前再次确认，禁止覆盖原片，写入完整后再替换目标文件。
- 修复中文及空格路径、JPEG 导出冲突统计、JPG 与同名 RAW 的评级和导出范围。连续修改星级和颜色按操作顺序保存。
- 原格式复制或移动 RAW、TIFF 等照片时同步复制已有的同名 XMP。移动时保留原目录的 XMP，以免其他照片丢失元数据。

Windows x64 可选安装程序或便携 ZIP。macOS Apple 芯片可选 DMG 或 ZIP，应用采用临时签名，未经 Apple 公证。

---

## v1.7.0（2026-12-11 发版）

**Pixora v1.7.0（城淵镜系列）**：根治哈苏 TIFF / 3FR / FFF 审阅打不开与色彩失真；补齐中画幅与其他厂商 RAW；导出时按哈苏文件强制提醒「原格式 / JPEG / 其他 RAW」三条保色路径。

### 一、根因

- 旧 `writeTiff()` 把整个 TIFF 读进内存，在尾部追加 IFD0 并改写 32 位头指针。哈苏 Phocus 导出的 16bit TIFF / BigTIFF 动辄数百 MB～数 GB，内存暴涨 + 偏移溢出会直接写坏原文件，表现为「审阅后打不开」。
- 3FR / FFF 从未进入扫描白名单，文件根本不入库。
- 内嵌 Hasselblad RGB / L*RGB 广色域 ICC 被 Qt 读进 `QImage`，但直接交给 QML 按 sRGB 显示，颜色发灰。
- tiled / 16bit TIFF 的 `setScaledSize` 解码失败后旧代码直接报「无法解码」，没有全尺寸解码兜底。

### 二、修复与新增

- **格式清单唯一化**：新增 `src/Core/PhotoFormats.h`，扫描白名单 / RAW 判定 / RAW 角标三处共用；补齐 3FR / FFF / IIQ / MOS / X3F / ERF / MEF / RWL / KDC / K25 / DCR / GPR 等 30+ 缺失 RAW 后缀。
- **色彩管线**：新增 `src/ImageEngine/ColorProfile.{h,cpp}`，读取 TIFF tag 0x8773（含 BigTIFF seek）与 JPEG APP2 ICC，解析 desc；显示前把内嵌色彩空间转 sRGB 并规整到 8bit；JPEG 导出时手工注入原始 ICC（含 L*RGB 曲线）。
- **解码兜底**：`ImageDecodeTask` 在 scaledSize 失败时改为全尺寸读取再缩放；哈苏 3FR / FFF 走内嵌 JPEG 预览路径，Windows 下也能显示。
- **元数据安全**：TIFF / DNG 改 sidecar XMP，原文件字节完全不变；修正 `writesEmbedded()` 用整条路径比较导致 JPEG 实际未写内嵌 XMP 的隐藏 bug。
- **导出提醒**：导出范围含哈苏文件时弹窗显示警告与三选一：原格式（默认推荐，字节级保留 16bit + ICC + HNCS）、JPEG（嵌入原 ICC、8bit 有损）、其他 RAW / DNG（原样复制，提示用 Phocus 转换）。RAW 一律不做有损转码。

### 三、哈苏正常流程（调研结论）

3FR（机身原始）→ Phocus 导入转 FFF（大端 TIFF，带调整）→ HNCS 渲染 → 导出 16bit TIFF（内嵌 Hasselblad RGB / L*RGB ICC）。完整保色只有三条稳妥路径：16bit TIFF 原样保留；JPEG 必须嵌入原 ICC；RAW→其他 RAW 在 Phocus 完成。Pixora 不是 RAW 解码器，3FR / FFF 显示的是机身预览而非 HNCS 重新渲染。

### 四、验证

- `python3 scripts/verify_v1_0_0.py` → `STATIC VERIFY OK`（28 cpp / 17 qml）。
- 新增 `tests/tst_colorprofile.cpp`：格式覆盖、哈苏识别、ICC 解析、广色域转 sRGB、JPEG ICC 注入幂等、TIFF XMP 原文件字节不变、JPEG 仍内嵌 XMP。
- 双平台 CI 构建、单元测试与安装包以 GitHub Actions 本次运行记录为准。

---

## v1.6.1（2026-12-09 发版）

**Pixora v1.6.1（城淵镜系列）**：修掉 v1.6.0 带出来的四处回归 + 预览窗信息区密度突变。

### 一、修复

- **设置页结构错乱**：外观页内容被误插进「关于与更新」页的 ColumnLayout 内部 → 关于页堆叠、外观页空白。现为 StackLayout 独立子页（导航第 4 项）。
- **系列名 vs 软件名**：「城淵镜」= 系列主名（`城淵镜系列`，仅出现在设置导航顶部与关于页标题上方）；软件名恢复 `Pixora`（窗口标题 / 菜单 / 状态栏 / Bundle 显示名 / 安装器 MyAppName）。
- **网格选中裁切 + 固定 4 列**：缩略图宽写死 `cellSize`，卡片内心宽却只有 `cellWidth-10`；选中边框 1→2px 叠加 hover `scale 1.012` 顶出单元格被 clip 切掉；列数由固定 `cellWidth` 决定，窗口变宽不增列。改为 `columns/colWidth/thumbSide` 统一推导 + `height: width` 正方形 + 取消 hover 放大。
- **快捷方式 / 任务栏图标不更新**：① 字符串 ID `IDI_ICON1` → 数字 ID `1`（资源管理器按数字 ID 升序取主图标）；② 版本资源硬编码 `1,4,1,0` → `pixora.rc.in` 模板由 CMake 注入 `PROJECT_VERSION`；③ 热更新后外壳用旧图标缓存 → Windows 补 `ie4uinit.exe -show`，macOS 补 `touch` + `lsregister -f`。
- **预览窗信息「格式突变」**：v1.5.5 把 6 行紧凑块改成 16 行全量列表 + 滚动区，从 1.5.x 直升 1.6.0 的机器第一次看到像排版坏了。现为核心 6 项常显 + 「更多 N 项」折叠。

### 二、验证

- `ctest` 全绿；`STATIC VERIFY OK`（27 cpp / 17 qml，新增 5.21 段断言）。
- 实机截图：网格四边边框完整、铺满无右侧留白、外观页独立、信息区 6 行 + 折叠、关于页品牌位置正确。

---

## v1.6.0（2026-12-09 发版）

**城淵镜 v1.6.0**：不再使用数据库，星级直接写进照片文件（XMP）；根治更新下载慢/失败；新增用户可切换主题色；「城淵镜」灯塔标识成为软件标识。

### 一、新增

- **XMP 星级写入**：`xmp:Rating`（0–5）遵循 Adobe 标准，Lightroom Classic 可直接读取；像素蛋糕按同一标准兼容（需用户端实测确认）。颜色标签同时写 `xmp:Label` 与私有 `pixora:ColorIndex`，审阅状态只写私有命名空间。
- **写入策略**：JPEG / PNG / TIFF / DNG 写进原文件 XMP 块；RAW（ARW/NEF/CR2/CR3/RAF/ORF/RW2/PEF/SRW/CRW/NRW）与 HEIC 写 `<basename>.xmp` sidecar，原文件不动。
- **主题色切换**：设置 → 外观，10 预设 + 自定义 HEX，QSettings `ui/accent` 持久化，`onAccent` 自动保证对比度。
- **城淵镜标识**：灯塔图标（icns/ico/png）+ 关于页品牌图；窗口标题、菜单、状态栏、Bundle 显示名、安装器显示名统一改名。内部工程名 / 仓库 / Release 资产前缀仍为 Pixora。

### 二、修改

- 三个 Repository 底层改为 XMP + 内存索引 + JSON（`state.json` / `history.json`），运行时不再有数据库连接。
- 更新下载：UserAgent + 20s 无数据超时 + `readyRead` 流式写盘 + 3 次重试 + `Range` 续传 + 可配置镜像 + zip 魔数校验。
- 扫描阶段星级从文件 XMP 读取，其他软件改过的星级能立刻反映。

### 三、删除

- SQLite 建库/事务/迁移代码与运行时连接（仅旧库只读迁移保留）。
- 迁移成功后自动删除 `pixora.sqlite3` / `-wal` / `-shm` 与 `PixoraUpdates/*.part`；失败保留旧库并提示。

### 四、判定规则依据

- 星级用 `xmp:Rating` 而非 EXIF Rating：前者是 LrC 与主流修图软件的权威字段。
- RAW 不写原文件：私有 RAW 容器原地改写风险高；sidecar 是 Adobe 标准做法。DNG 是 TIFF 容器，可在 IFD0 追加 XMP 标签 0x02BC。
- 更新失败根因（实证）：`src/main.cpp:71` 系统代理已启用；旧 `UpdateChecker.cpp` 下载请求无 UserAgent/无超时，`readAll()` 整包进内存后再整体写盘；`github.com/releases/download` 302 到 `objects.githubusercontent.com` 国内慢/断，且无重试续传 → 卡住永久 busy、断了从头再来。

### 五、安全边界 / 隐私

- JPEG/PNG/TIFF/DNG 原文件会被改写（仅 XMP 元数据，像素不变），临时文件 + 原子替换；RAW/HEIC 原文件绝不改动。
- 旧库迁移逐条读取，任一条失败即中止并保留旧库；只删应用数据，不碰用户照片。
- 照片与评级只存本机；仅用户主动检查更新时联网访问 GitHub Releases 或配置镜像。

### 六、验证

- `ctest` 11 组：91 通过 / 2 跳过 / 0 失败。
- `STATIC VERIFY OK`（27 cpp / 17 qml），新增 5.20 段断言。
- 构建通过，离屏 QML 启动零报错。

---

## v1.5.5（2026-12-08 发版）

**RAF（富士 RAW）无法解析修复 + 审阅进度胶囊布局修复 + 详细信息完整化**。稳定性补丁版；v1.5.4 的 Dock 宽度与微信 RAW 缩略图修复全部保留。

### 一、修复（按用户反馈逐条对应）

| # | 用户反馈 | 根因 | 修复 |
|---|---|---|---|
| 1 | RAF 文件无法解析 | RAW 解码靠「扫描文件里的 JPEG 段（SOI..EOI）」取内嵌预览。旧实现**裸扫 `FF D9`** 判断段结束；而富士 RAF 的预览 JPEG 在 APP1(Exif) 段里嵌着一张完整的 EXIF 缩略图（自带 SOI..EOI）——扫描器在缩略图的 EOI 处误判主图结束，把段截断在 APP1 中间，解码必然失败。文件本身完全正常 | ① 新增 `jpegExtentAt()`：按 JPEG marker 结构逐段遍历，带长度的段（含 APP1）整段跳过，只有 SOS 之后的熵编码数据才找 EOI，并正确跳过 `FF00` 转义 → 段边界精确到真实 EOI；② 新增 `RawMetadata::rafPreviewRange()`：直接读 RAF 文件头 84/88 处的预览偏移/长度作为首选候选段（小端/大端双尝试 + 「该偏移处必须是 JPEG SOI」硬校验），跳过全文件扫描；③ `RawMetadata::findFirstJpeg()` 同样改为结构遍历，RAF/DNG 的尺寸兜底不再被缩略图截断 |
| 2 | 审阅模式「几分之几」胶囊装不下文字，还会和文件名互相覆盖 | `RowLayout` 只认 `Layout.preferredWidth`；旧代码只写了 `width: positionLabel.implicitWidth + 16`，而 Rectangle 的 `implicitWidth` 为 0 → 布局按 0 宽排版，文字左右溢出胶囊并压到文件名上 | 改 `Layout.preferredWidth: positionLabel.implicitWidth + 18` + `Layout.preferredHeight/maximumHeight: 22` + `Layout.alignment: AlignVCenter`；文件名 `Label` 补 `Layout.minimumWidth: 0` 保证可压缩 + `ElideMiddle` |
| 3 | 文件信息展示不够详细 | EXIF 只解析 10 个字段，文件系统层面信息只有修改时间与路径 | ① `ExifReader::Data` 扩展到 35 个字段：曝光补偿、曝光程序/模式、测光模式、闪光灯、白平衡、光源、主体距离、数码变焦、场景类型、色彩空间、影像分辨率、方向、35mm 等效焦距、最大光圈、镜头品牌/序列号、机身序列号、软件、作者、版权、图像描述、唯一 ID、GPS 海拔/UTC 时间、数字化时间；② 新增 `AppController::fileInfo()`：创建时间、访问时间、文件权限、所在文件夹、扩展名、是否 RAW、是否成组；③ 预览面板把「详细信息」与「拍摄参数（EXIF）」合并进同一滚动区，新增像素总数、宽高比、无 EXIF 时的明确提示；④ EXIF 标签全部中文化，时间统一为 `yyyy-MM-dd HH:mm:ss` |

### 二、判定规则依据 / 技术细节

- **为什么不能裸扫 `FF D9`**：JPEG 允许在 APP1/APPn 段内存放任意二进制（EXIF 缩略图就是完整 JPEG）。只有按 marker 语义分段遍历，才能区分「段内数据」与「段结束标记」。
- **RAF 字节序**：dcraw/libraw 用全局 `order`（小端）读取头内 84/88 字段，部分第三方文档写大端。实现两种都试，并用「偏移处必须是 `FF D8 FF`」做硬校验，错解几乎不可能命中。
- **RAF 两处必须一致**：解码路径（`ImageDecodeTask`）与元数据路径（`RawMetadata::quickInfo`）都使用同一份 `rafPreviewRange`，避免「能预览但信息里没尺寸」。
- 结构遍历的熵编码区用块内 `indexOf` 跳跃，不做逐字节比较；17MB ARW 全文件扫描在毫秒级。

### 三、安全边界 / 隐私

- 只读解析文件头与内嵌 JPEG 字节，**绝不修改原始文件**；仍不写 XMP、不改 EXIF。
- 段扫描有 512MB 上限与 4MB 头读取上限，防止异常文件造成内存峰值。
- 照片、评级、审阅会话、EXIF 全部只存本机；仅在「检查更新」时访问 GitHub Releases。

### 四、验证

- `ctest` 11 组 92 用例：90 通过 / 2 跳过 / 0 失败。
- 新增回归测试 `rafPreviewWithExifThumbnail`：构造「RAF 头 + 预览 JPEG（APP1 内含完整 EXIF 缩略图）+ CFA 数据」，断言段边界取到真实 EOI、`rafPreviewRange` 正确、缩略图解码尺寸为 240×160（误用内嵌缩略图会得到 160×120）。同一测试覆盖小端与大端两种头写法。
- `STATIC VERIFY OK`（25 cpp / 17 qml），新增断言：`jpegExtentAt` 结构解析存在、禁止裸扫 `FF D9`、`rafPreviewRange` 被使用、进度胶囊必须用 `Layout.preferredWidth`、预览面板必须按行模型展示 + 使用 `fileInfo`。
- 离屏渲染：真实 SONY ARW 的详细信息完整（14 行文件信息 + 24 条 EXIF）；模拟 RAF 在主界面网格与审阅模式下均正常显示缩略图；审阅顶部「1 / 5」胶囊完整包住文字，与文件名不重叠。

---

## v1.5.4（2026-12-08 发版）

**审阅 Dock 宽度溢出修复 + 微信转码 RAW 缩略图黑屏修复**。稳定性补丁版；v1.5.3 的标记方式多选 / Dock 工作台 / 图片信息兜底全部保留。

### 一、修复（按用户反馈逐条对应）

| # | 用户反馈 | 根因 | 修复 |
|---|---|---|---|
| 1 | 审阅 Dock 工作台的星级/颜色组件超出边界 | 容器固定 `width: 520`，内部实际占位约 587px（边距 36 + 标签 44 + 五星 226 + 分隔线 1 + 六色点 220 + 间距 60），初版未逐项计算 | 按内容算清自然宽度 600px；内容固定布局后整体等比缩放（`fitScale`）到容器宽度 `min(600, 父宽-24)`，窄窗口不越界 |
| 2 | 微信转过的 RAW 能预览、能审阅，但首页网格看不到缩略图 | RAW 缩略图旧逻辑只挑一段：优先 ≥48KB 中最小段；无 ≥48KB 段时退回**最小段**——微信转码后内嵌段常全部 <48KB，最小段多损坏/极小，解码失败；预览走最大段故正常 | 改为候选段按优先级**逐个试解码**：缩略图先 ≥48KB 最小段、再按长度降序试其余段；预览仍最大段优先。任一成功即返回 |

### 二、说明（非缺陷）

- 审阅顶部「1 / 34」下方的椭圆形/胶囊 = 当前照片位置指示（第几张 / 共几张），`radius: 11` 圆角胶囊，正常功能。
- 首页卡片右下角蓝色圆形 = 选中标记，表示照片已选中，底部才会显示「已选 N 张」。

### 三、判定规则依据 / 安全边界 / 验证

- 容器宽度必须由内容反推 + 等比缩放兜底；RAW 内嵌段的「大小」与「可解码」是两回事，必须有降级链。
- 只读内存中的 JPEG 字节试解码，不改动原文件；有限次尝试，无无限重试。
- `ctest` 11 组 89 用例：87 通过 / 2 跳过 / 0 失败（新增 `rawThumbnailFallsBackToLargerSegment`）；`STATIC VERIFY OK`（25 cpp / 17 qml，新增 Dock 宽度与 RAW 选段断言）；离屏渲染确认 Dock 无溢出。

---

## v1.5.3（2026-12-08 发版）

**审阅标记方式可多选 + Dock 底部工作台 + 图片信息读取根治 + Windows 审阅覆盖层修复**。

### 一、新增 / 修复（按用户反馈逐条对应）

| # | 用户反馈 | 根因 | 修复 |
|---|---|---|---|
| 1 | 审阅模式只支持固定标记方式，希望设置里勾选「右键 / 数字键盘 / 底部工具栏」 | 旧版右键与数字键盘硬编码启用，没有设置项；底部也没有可点击的星级工作台 | ① `AppController` 新增 `reviewMarkMethods`（QSettings `review/markMethods`，默认右键 + 数字键盘）与 `toggleReviewMarkMethod`；② 设置-审阅模式页新增三个可多选卡片；③ `ReviewMode` 按设置项启用右键、数字键（0–5 星级，R/G/B/Y/P/V 颜色）；④ 新增 `ReviewMarkDock.qml`：Dock 风格工作台，左侧五颗矢量星、右侧六个颜色点，点击即标记当前照片，再次点击同色取消 |
| 2 | 又出现「图片读不到文件信息，只剩 EXIF」 | 两个独立根因：① `QImageReader::size()` / `probe.read()` 对 14/16 位精度 JPEG、缺 `ImageLength` 的 TIFF 都会失败，但文件头 SOF / IFD 里的宽高有效——旧版没有头部解析兜底，尺寸永久留 0×0；② 预览面板的非 fillHeight 信息块一旦被挤成 0 高就会整块消失（v1.4.8 曾修过，本次把红线写死） | ① `ExifReader::pixelSize()` 从 JPEG SOF / PNG IHDR / TIFF IFD0 / Exif 子 IFD 直接解析宽高并带回方向；② `FileScanner` 在解码兜底失败后调用它（RAW 仍走 `RawMetadata`，避免方向交换两次）；③ `PhotoRepository::setPixelSize` + `PhotoLibrary::applyPixelSize` 支持旧库 0×0 懒修复；④ `requestPreview` 打开老照片时自动补尺寸并 `dataChanged` 刷新预览；⑤ 保留 `Layout.minimumHeight: implicitHeight` 并加静态断言 |
| 3 | Windows 审阅模式左上角仍能触发「打开文件夹」悬浮提示，且有默认 Button 样式 | ① `reviewOverlay` 是矩形，本身不吞鼠标 hover，底层主界面的「打开文件夹」Button 仍收到 ToolTip；② `ApplicationWindow.menuBar` 不属于内容区，覆盖层盖不到，Windows 下仍显示「文件/审阅/整理/帮助」；③ 审阅左右导航按钮用了 8 位色 `#7AA2FFFF`（alpha=0x7A 的青色，不是主题蓝） | ① 覆盖层加全尺寸 `MouseArea`（`acceptedButtons: Qt.AllButtons` + `hoverEnabled`）吞掉穿透；② 菜单栏 `visible/enabled: !App.review.active`；③ 导航按钮改 `theme.accent / accentHover` |

### 二、判定规则依据

- 标记方式默认保留右键 + 数字键盘：老用户升级后操作习惯不变；全部关闭时强制保留右键，避免「开了审阅却无法标记」。
- 底部工作台纯点击、不使用 `Button` 默认样式：延续 v1.4.8「弹窗/菜单主题一致」要求，避免 Basic 风格灰白按钮。
- 尺寸兜底优先级：文件头解析 > 解码读整图 > 留 0；RAW 不混用通用头解析，方向只交换一次。
- 审阅覆盖层吞鼠标：review 是模态体验，底层主界面在审阅期间不应响应 hover/click。

### 三、修改文件

```
新增 qml/components/ReviewMarkDock.qml
改   src/Application/AppController.{h,cpp}（reviewMarkMethods + 尺寸懒修复）
改   src/ImageEngine/ExifReader.{h,cpp}（pixelSize 头解析）
改   src/FileSystem/FileScanner.cpp（尺寸兜底链）
改   src/DataStorage/PhotoRepository.{h,cpp}（setPixelSize）
改   src/PhotoManager/PhotoLibrary.{h,cpp}（applyPixelSize）
改   qml/main.qml（设置多选卡片 + 菜单栏隐藏 + 覆盖层 MouseArea）
改   qml/components/ReviewMode.qml（标记方式开关 + Dock + 导航按钮配色）
改   qml/components/FilterBar.qml（未评级文字父作用域绑定修正）
改   pixora.qrc / CMakeLists.txt / workflow / verify（新组件与版本 1.5.3）
改   tests/TestClasses.h / tst_filesystem.cpp / tst_exifreader.cpp（2 条回归）
```

### 四、安全边界 / 隐私 / 验证

- 只读文件头（前 4MB）解析尺寸，不上传、不联网、不修改原图；数据库只写 Pixora 自己的索引与尺寸字段。
- 覆盖层 MouseArea 只在该 `reviewOverlay` 内生效，退出审阅立即恢复主界面交互。
- `ctest` 11 组 88 用例：86 通过 / 2 跳过 / 0 失败；`STATIC VERIFY OK`（25 cpp / 17 qml）。
- 离屏 QML 渲染实测：设置页三个卡片文字完整、末尾行为两卡未挤压；审阅模式顶部菜单栏消失、底部 Dock 出现且不遮挡照片。

---

## v1.5.2（2026-12-07 发版）

**2 项 Windows 专项修复 + 侧栏滚动体验优化**：Windows 位置栏图标从通用目录图标升级为专属 shell 图标；位置区条目过多自动滚动。

### 一、修复

| # | 用户反馈 | 根因 | 修复 |
|---|---|---|---|
| 1 | Windows 下左侧位置栏每一项左侧图标全部是"异常图标或没有图标" | Windows nativeSystemIcon 对所有 kind 都用 `FILE_ATTRIBUTE_DIRECTORY` 拿通用目录图标 —— 完全没有分支处理 home/downloads/documents 等位置；requestImage 的 qrc 兜底只覆盖 folder/folder-open，其他 kind 失败后填透明图 | ① 重写 Windows native：`SHGetKnownFolderPath` 拿每种位置的真实 shell 路径 + `SHGetFileInfo` 取专属图标；② 兜底链：native → qrc → **QPainter 矢量兜底（覆盖所有 kind）** |
| 2 | 位置区超过一定程度要加滚动条 | 位置区用 Repeater（无限撑高 ColumnLayout），没有 ScrollBar | 改为 ListView（`preferredHeight: 170`，约 6 项可见），`ScrollBar.AsNeeded`，条目超过自动滚 |

### 二、关键代码

- `SystemIconProvider.cpp`：Windows `SHGetKnownFolderPath` + `paintFallbackIcon` 矢量兜底覆盖所有 kind
- `FolderPanel.qml`：位置区 `Repeater` → `ListView` + `ScrollBar.AsNeeded`

### 三、验证

- **100% 测试通过**
- **STATIC VERIFY OK**

---

## v1.5.1（2026-12-07 发版）

**4 项用户反馈的 UI/UX 缺陷修复**：文件夹图标、星级筛选取消、审阅模式过强黄色、快捷键提示持久化。

### 一、修复（按用户报的问题逐条对应）

| # | 用户反馈 | 根因 | 修复 |
|---|---|---|---|
| 1 | 首页左侧文件夹图标变成"异常图" | macOS `SystemIconProvider` 固定取 `/Applications` 的系统图标，但 TCC 未授权 Full Disk Access 时 `iconForFile:` 返回 nil → provider 填 32×32 透明图 | 改用 `/Users` 作为兜底（必定可访问）；native 失败时回退到 qrc 资源文件夹图标 |
| 2 | 星级筛选点击后再次点击取消不了 | `hasRating()` 是 Q_INVOKABLE 函数，QML 绑定看不到它对 `ratings` property 的依赖 → toggleRating 后 UI 不刷新 | FilterBar 选中态改用 `ratings.indexOf(rating) >= 0` 直接绑定 Q_PROPERTY，NOTIFY filterChanged 自动触发重绘 |
| 3 | 预览模式上下黄色太抢眼 | 顶部/底部 bar 背景 `#FF6B6B14` 是**完全不透明的黄绿色**（AA=FF, RGB=(107,107,20)） | 改成 8% 透明度深色 `#1408090D`，视觉退居背景 |
| 4 | 快捷键提示需要"不再提醒" | `showHints` 硬编码为 true，不持久化 | 新增 `reviewHintsDismissed` Q_PROPERTY（QSettings）；底部提示条加"不再提醒"按钮 + 立即关闭按钮；H 键切换时同步状态 |

### 二、不影响的范围

- 核心业务（扫描/评级/审阅/整理/导出/更新）无改动
- 数据库 schema 无迁移
- 配置项兼容旧版本（`review/hintsDismissed` 是新 key，不存在时默认为 false → 首次仍显示提示）

### 三、验证

- **STATIC VERIFY OK**（25 cpp / 16 qml / 双平台 workflow）
- App 正常启动，无 QML 报错

---

## v1.5.0（2026-12-07 发版）

**功能 + 视觉双重版本**：新增 6 种 RAW 格式支持、星级/颜色精确多选筛选、独立导出、最近打开记录，并按 Apple HIG 把界面重做为中性灰阶。

### 一、修复与新增（按用户报的问题逐条对应）

| # | 用户报的问题 | 根因 | 修复 |
|---|---|---|---|
| 1 | 奥林巴斯相机的 RAW 文件不支持 | 三处叠加：① `FileScanner::supportedExtensions()` 是唯一入库白名单，缺 `orf/rw2/pef/srw/crw/nrw` → 文件根本不进列表；② `RawMetadata::looksLikeTiff()` 只认标准 TIFF magic `42`，ORF 是 `IIRO`/`MMOR`（读出 `0x4F52`）、RW2 是 `IIU\0`（`0x0055`）→ 尺寸/方向全丢；③ 部分机型 IFD0 宽高是缩略图尺寸 | 白名单补 6 个后缀；`looksLikeTiff()` 加厂商私有 magic；IFD0 宽高 <1000 时继续读 Exif 子 IFD `0xA002/0xA003`，再兜底内嵌 JPEG SOF |
| 2 | 通过星级导出，选多种星级只导出一档 | 星级筛选是**单选下拉**且语义为「最低星级」，导出数据源又只取 `selectedPhotos()` → 界面上压根选不了多档 | `FilterModel` 改精确多选集合（`ratings`/`colorLabels`），星级/颜色平铺成 toggle；新增 `Organizer::exportTo()`（平铺复制、不建分类子目录）+ `AppController::exportPhotos()` |
| 3 | 左侧顶部应保存上次打开的文件夹 | 无持久化 | `AppController::recentFolders`（`QSettings history/recentFolders`，MRU 上限 10，读取时过滤已删目录），`FolderPanel` 顶部「最近」分组，组头「清除」+ 行内移除 |
| 4 | 用 apple-design skill 重设计 UI | 旧主题偏蓝紫、渐变拼接、白字对比度不足 | 中性灰阶 token；渐变全改纯色；`textMuted` 3.90:1 → 5.36:1；强调底白字 ≈2.6:1 → 深色字 ≈8:1；新增矢量图标层 `PixoraGlyph`/`PixoraIcons` |

### 二、新增功能

- **RAW**：`.ORF`（奥林巴斯）、`.RW2`（松下）、`.PEF`（宾得）、`.SRW`（三星）、`.CRW`（早期佳能）、`.NRW`（尼康 Coolpix）。
- **筛选**：星级 5 颗 + 「未评级」共 6 个可同时点亮的按钮；颜色 6 个色点同样多选。命中集合内任意一档即通过。
- **导出**：`文件 → 导出…` 与批量浮条「导出」。数据源 = 有选中项 → 导出选中项；无选中 → 导出当前筛选结果。导出前预检数量/范围/冲突数。
- **最近打开**：MRU 10 条，重启仍在，失效路径自动过滤。

### 三、修改

- `main.qml` 内联筛选栏抽出为 `FilterBar.qml`（两行结构：搜索/排序/升降序/重置/视图切换 + 星级/颜色/状态）。
- 窗口标题改为「当前文件夹名 — Pixora」；最小宽 1180→1280（平铺后需要更宽中间区）。
- 菜单栏底色、菜单项、按钮全部改语义 token，QML 内不再硬编码色值。

### 四、删除

- 星级、颜色两个下拉框（改平铺）。
- 全部旧蓝紫硬编码色值（`#6C8CFF`、`#22D3EE`、`#0D0F14`、`#141821`、`#96A2B8`、`#667187`）。
- `OpenFolderDialog.qml`（已由系统目录选择器替代）。
- 无功能删除：原始照片永不修改、永不删除。

### 五、优化

- 两种筛选语义互斥：选「最低星级」自动清空精确集合，反之亦然，避免条件叠加后得到空结果。
- 星级/颜色选中态同时改变**形状**（实心 vs 描边、色点放大 vs 缩小），不只靠颜色区分。
- 每个 toggle 可点区域 24×24，全部带 ToolTip 文字标签。

### 六、判定规则依据

- **RAW 白名单三处必须一致**：入库判定、`isRawSuffix()`、`isRawFormat()`。少任何一处该厂商 RAW 整段失效（ORF 漏的就是第一处）。
- **厂商 magic 与字节序无关**：`IIRO` 与 `MMOR` 都读出 `0x4F52`，`IIU\0` 读出 `0x0055`，一个常量足够。
- **下拉框只用于互斥选项**：星级/颜色为多选 → 平铺；排序/审阅状态互斥 → pop-up / segmented。
- **导出 ≠ 分类整理**：导出平铺复制到一处；分类整理按规则建子目录。数据源与目录结构都不同，不能复用。
- **主题色只用语义 token**：QML 禁止硬编码色值，否则改一处漏一处必然风格漂移。

### 七、安全边界

- 不修改原始照片像素与 EXIF；评级/颜色/审阅状态只写本地数据库。
- RAW 只读文件头与内嵌 JPEG 预览，不做像素级解码。
- 导出默认复制；选移动时同样走冲突策略（自动重命名/跳过/显式覆盖），无静默覆盖。
- 最近打开仅存本机 `QSettings`，可随时清除。

### 八、验证

- 构建通过；单元测试 **11 个测试类 88 个用例**（86 通过 / 2 跳过 / **0 失败**），本轮新增 8 个回归用例。
- 新增测试：`rawExtensionsCoverAllVendors`、`scanIncludesOlympusOrf`（构造最小 ORF，校验入库 + 方向 6 导致宽高交换）、`multiRatingFilter`、`multiColorFilter`、`ratingSetAndMinRatingExclusive`、`exportFlattened`。
- 静态 verify 通过（25 cpp / 16 qml），本轮新增 5.16 共约 40 项断言，含「筛选栏只允许 1 个下拉框」「main.qml 不得出现 Gradient」「旧配色不得残留」等反向断言。
- 真机截图核对：构造含 ORF + RW2 的测试目录，两类文件均出现在网格、有缩略图、方向正确。

---

## v1.4.9（2026-12-06 发版）

**缩略图失败恢复 + 解码兜底统一版**。用户反馈 v1.4.8 后部分 jpg/jpeg/png 仍「无法解析」或「只剩 EXIF」，用证据链重新定位，找到并修复 4 处 v1.4.8 未触及的缺陷。

| # | 缺陷 | 根因 | 修复 |
|---|---|---|---|
| 1 | 部分照片永久「无法解析」，重开/重扫都不恢复（🔴 核心） | `ImageCache::submit()` 缩略图 key 是裸 `photo.id`、预览才是 `full:+id`；`onFailed()` 却硬编码 `full:+photoId` 校验 generation → 缩略图失败时校验必然不通过 → pending 永久残留（永不重试）+ `imageFailed` 信号丢失 | `onFailed()` 同时核对两个 key，命中才清 pending + 发信号 |
| 2 | 非常规 JPG/PNG 在网格显示「无法解析」 | PhotoGrid/PhotoList/ReviewMode 侧面槽用 `App.imageUrl(path)`（= `QUrl::fromLocalFile`）直读原文件，**绕过 ImageDecodeTask 的 qlmanage 兜底** | 三处去掉直读，缩略图未就绪留空，靠 `requestThumbnail` + `imageReady→thumbnailVersion++` 重取 |
| 3 | 预览面板空白、无低清图也无错误提示，只有 EXIF | `PreviewImageProvider` 无缓存返回 1×1 透明图，QML 判为 `Image.Ready` → 低清兜底层隐藏、错误提示永不显示 | provider 返回空 QImage；QML 错误提示加 `lowRes.status !== Ready` 守卫，避免过渡态误报 |
| 4 | 详细信息尺寸显示「—（无法读取）」 | 尺寸只在 FileScanner 赋值一次，`QImageReader::size()` 失败的非常规图永久 0×0，无重算路径 | `size()` 失败时对非 RAW 用 `read()` 兜底取尺寸 |

- **排除的假设（有数据支撑）**：① 自写 Qt 探针扫 `图片上传/.workbuddy` 全部 41659 张 jpg/jpeg，size/read 零失败 → 不是 Qt 解码器问题；② 数据库 97 张里 PNG 14 张全部有尺寸、JPEG 除 3 个 0 字节文件外都有 → 不是扫描普遍丢尺寸；③ 离屏实测确认 v1.4.8 的 `minimumHeight` 布局修复有效 → 不是布局挤压。
- **防回归**：verify 5.15 共 9 项断言（含三处 `App.imageUrl` 反向断言、provider 无 1×1 图、onFailed 双 key、尺寸兜底）；新增回归测试 `TestImageCache::thumbnailFailureClearsPending()`（坏 PNG → `imageFailed` 发出 + `pendingTasks()==0`）。
- **验证**：构建通过；11 组测试类 78 用例通过（0 失败 2 跳过）；静态 verify OK。
- **验证局限**：离屏无视图渲染不触发 `requestThumbnail`，缩略图产出无法靠离屏验证，核心逻辑由上述单元测试覆盖。
- **安全边界**：不修改原始照片像素与 EXIF；Quick Look 兜底只读文件生成临时缩略图，无网络。

---

## v1.4.8（2026-12-05 发版）

**弹窗交互 + 筛选重置 + 菜单主题 + 照片解析** 综合补丁版，修复用户实测反馈的 5 项问题，双平台（macOS arm64 + Windows x64）同批发版。

| # | 问题 | 根因 | 修复 |
|---|---|---|---|
| 1 | 弹窗底部都有关闭按钮行 | main.qml 四个弹窗 footer 只有「关闭/知道了/好」；ResultDialog footer 是「返回主界面/继续审阅」；OrganizeDialog 主弹窗有「取消」，两个确认子弹窗**根本没有标题栏叉号** | 删 main.qml 四个 footer + 删 `PixoraDialogFooter` 组件；ResultDialog 删 footer、「继续审阅」移入内容区、叉号关闭等价 `actionRequested("home")`；OrganizeDialog 删「取消」，新增 `SubDialogHeader`（标题+叉号），叉号走 `reject()`（confirmMove 会正确回滚 moveCheck） |
| 2 | 「清除」表意不明、点了没效果 | 文案只说「清除」；`FilterModel::clear()` **不重置排序**；无任何条件时点击本来就无事发生且无反馈 | 改名「重置筛选」+ ToolTip；点击重置 搜索/星级/颜色/审阅状态/排序 并强制回写四个下拉框；`hasAnythingToReset` 无条件时置灰；点击后 1.2s 显示「已重置」 |
| 3 | 批量浮条点评级/颜色弹出的选择框是白色 | 这两个 `Menu` 是**裸 `Menu`**，没换成 `PixoraMenu`（菜单栏那几个已换，所以只有这两个白） | 改 `PixoraMenu`；新增 `PixoraColorMenuItem`（深色 + 前置色点） |
| 4 | 部分 JPG 无法解析 | 日志实证四类：① `zero_*.jpg` 是 **0 字节空文件** ② **14/16 位精度 JPEG** Qt libjpeg 不支持，且 `qlmanage` 兜底进程被提前销毁（`QProcess: Destroyed while process is still running`）③ QML 对 RAW 用 `App.imageUrl(path)` **直读原文件**必然失败 ④ 非 RAW 也走 `extractEmbeddedJpeg`，对普通 JPEG 扫 SOI/EOI 会截出错误片段 | ① FileScanner 跳过 0 字节文件 + `emptyFilesSkipped` 信号 → 状态栏提示 ② Quick Look 超时 12s→20s、kill 后 `waitForFinished(3000)` ③ `extractEmbeddedJpeg` 限定 RAW 后缀 ④ QML 三处 RAW 等 provider 出缩略图，显示「RAW 预览生成中…」⑤ 解码失败补 `qWarning` 落日志 |
| 5 | 预览时文件信息丢失、只剩 EXIF | 非 fillHeight 的信息块**没有 `Layout.minimumHeight`**，窗口变矮时被 ColumnLayout 挤成 0 高度（EXIF ScrollView 有 minHeight 所以只剩它） | 三处加 `Layout.minimumHeight: implicitHeight`；空值显示「—（无法读取）」而非 `0 × 0`；新增「状态」行，解码失败时明确提示 |

- **防回归**：`scripts/verify_v1_0_0.py` 新增 5.14 共 19 项断言，含「main.qml 不得出现 `footer:`」反向断言。
- **验证**：构建通过；11 组测试类 77 用例通过（0 失败 2 跳过）；静态 verify OK；离屏实跑问题照片目录 90s —— 3 个空文件被跳过、`Error decoding` 0 条、`QProcess: Destroyed` 0 条、解码失败 0 条、QML 报错 0 条。
- **安全边界**：不修改原始照片像素与 EXIF；0 字节文件只跳过入库、不写不删；Quick Look 兜底只读文件生成临时缩略图，无网络。

---

## v1.4.7（2026-12-05 发版）

**菜单栏修复版**：用户澄清「工具栏」指的是窗口内的「文件 / 审阅 / 整理 / 帮助」菜单栏。macOS 截图放大确认：这行只出现在屏幕顶部的系统菜单栏、窗口内没有——Qt 6.8+ 把 QML MenuBar/Menu 默认原生化了。

- **根因**：Qt 6.8+ 默认 `Menu`/`MenuBar` 原生化，macOS 上 QML MenuBar 被交给系统菜单栏（窗口内不可见），下拉菜单也丢自定义主题。
- **修复**：`src/main.cpp` 在 `QGuiApplication` 构造前设置 `Qt::AA_DontUseNativeMenuBar` + `Qt::AA_DontUseNativeMenuWindows`（两个属性必须构造前设置），菜单栏回到窗口内、下拉菜单由 QML 绘制，与 Windows 一致。
- **防回归**：`scripts/verify_v1_0_0.py` 5.13 断言两属性存在且在构造前、四个菜单项（文件/审阅/整理/帮助）齐全。
- **保留**：v1.4.6 撤销重复工具栏、v1.4.5 的星级点亮与 EXIF 去 NUL 修复均不变。
- **验证**：构建通过；11 组 75 用例全绿；静态 verify OK；QML 离屏启动零报错。
- **安全边界**：只改 QML 菜单呈现方式，不涉及文件读写/网络；原始照片永不修改。

---

## v1.4.6（2026-12-05 发版）

**回退版**：用户实测确认「上一版（v1.4.4）的单行筛选栏就是符合要求的工具栏」，v1.4.5 误把「Mac 版没有工具栏」理解为工具栏被删、额外加了一行顶部工具栏——与筛选栏功能重复（打开文件夹/视图切换各出现两次），自定义 Button 的 `contentItem: Row` 与固定 `implicitWidth` 在 RowLayout 里宽度计算冲突，按钮文字挤压重叠、点击区域错乱、无法正常使用。

- **删除**：`qml/main.qml` 中 v1.4.5 新增的 `ToolBarButton` 组件与 `header: Rectangle` 整块（约 110 行），恢复 v1.4.4 的单行筛选栏布局；菜单栏、筛选栏、底部浮条、右键菜单中的全部原有操作入口不变。
- **保留**：v1.4.5 的两项真实修复——PhotoGrid/PhotoList 星级快照（`cardRating`/`rowRating`）点亮修复、EXIF ASCII 去尾部 NUL 与内联 GPS 字段修正。
- **防回归**：`scripts/verify_v1_0_0.py` 把 v1.4.5 的「工具栏必须存在」检查改成 v1.4.6 反向断言（`ToolBarButton` / 「顶部工具栏」不得出现在 main.qml），并校验单行筛选栏存在。
- **判定依据**：顶部只保留一行操作入口；RowLayout 中 Button 不得同时自定义 `contentItem: Row` 与固定 `implicitWidth`。
- **验证**：CMake + Ninja 构建通过；11 组测试类 75 用例全绿；静态 verify 通过；App offscreen 启动 QML 零报错；双平台 CI 与四资产见 Release 关联 run。
- **安全边界**：不修改原始照片像素与 EXIF，评级/标签/审阅状态仅存本地数据库；EXIF 解析只读文件头，无网络。

---

## v1.4.5（2026-12-05 发版）

修复用户实测反馈的 3 项问题，双平台（macOS arm64 + Windows x64）同批发版：

| # | 问题 | 根因 | 修复 |
|---|---|---|---|
| 1 | Mac 版没有工具栏 | v1.1.0 起独立工具栏被移除，操作分散在菜单 / 筛选栏 / 底部浮条（两端共用同一套 QML，非平台差异） | 菜单栏下方恢复顶部工具栏：打开文件夹 / 刷新 / 列表·缩略图 / 评级 / 颜色 / 分类整理 / 开始审阅 / 恢复进度 / 设置 / 关于；筛选条件仍在下方筛选栏，不重复 |
| 2 | 文件名下方五颗星始终空心 | `Repeater { model: 5 }` 的 delegate 里写 `index < model.rating`，`model` 被 Repeater 自己的整数模型遮蔽，`rating` 恒 undefined（右侧预览显示 4 星、卡片仍全空） | 卡片 delegate 层取星级快照 `cardRating`（PhotoGrid）/ `rowRating`（PhotoList），Repeater 用快照判断；PreviewPane 用 `root.viewPhoto.rating` 不受影响 |
| 3 | 文件信息中相机品牌/型号后面乱码 | EXIF ASCII（Make/Model/LensModel）以 NUL 结尾，`QString::fromUtf8(...).trimmed()` 的 `trimmed()` 不去除 `\0`，控制字符被渲染成方块 | `asciiValue()` 截断到首个 NUL；同时修正 `count<=4` 内联 ASCII（GPS N/S、E/W）被误当偏移量读取的问题 |

新增测试：`tst_exifreader` 3 用例（ASCII 去 NUL / 内联 GPS 方向 / 无 EXIF 不生成虚假信息）。
其他改动：workflow 删除重复的两段旧 Release body（v1.4.3/v1.4.4 残留），Release 页只展示当前版本说明。
验证：CMake + Ninja 构建通过；11 组测试类 75 用例全绿；静态检查 12 项 v1.4.5 新增检查通过；App offscreen 启动 QML 零报错。
安全边界：EXIF 解析只读文件头（JPEG APP1 / TIFF 前 2MB），不修改原始照片像素与 EXIF，无网络访问。

---

## v1.4.4（2026-12-05 发版）

> 版本核验（A3）：`ratingsVersion` 机制已包含在 tag v1.4.3（commit a3c5f64）的发布物中；
> 本轮 A/B/C/D 四组修复随 v1.4.4 发布（CMakeLists 与 workflow `env.PIXORA_VERSION` 已同步 bump）。
> 注：docs/RELEASE_NOTES.md 在 v1.4.2/v1.4.3 两轮未随版更新（停留在 v1.4.1），本轮起恢复随版维护。

### A 组：星标状态刷新修复（核心 Bug）

- **改动文件**：`src/ReviewEngine/ReviewEngine.h/.cpp`、`qml/components/ReviewMode.qml`、`qml/components/PreviewPane.qml`
- **根因**：`currentPhoto` 快照属性（NOTIFY=cursorChanged）在 `setRatingForId`/`setColorForId` 改星后**不重发 NOTIFY**，绑定它的 QML 收不到通知；PreviewPane 的 `refreshFromModel` 在 `rowForId<0` 时静默 return，留下「永不刷新」死角。
- **行为变化**：
  - 改当前照片星级/颜色 → 补发 `cursorChanged`（仅当前照片受影响时），`ratingsVersionChanged` 恒发；
  - ReviewMode 中心槽位 `photoData` 改为直接绑定 `App.review.currentPhoto`（NOTIFY 驱动），侧面槽位保留 currentIndex/ratingsVersion 依赖；
  - PreviewPane：`rowForId<0` 时打印一次 qml 日志并清空 `_synced` 回退外部绑定；新增 `Connections` 监听 `App.review.ratingsVersionChanged` 强制刷新——审阅模式改星，主界面预览面板实时跟随。
- **用户可见**：审阅模式右键菜单 / 数字键 1~5 快速星标后，照片下方星级 Row、右侧预览面板即时刷新，无需重新点击。
- **A4 结论**：PhotoGrid 星标走 `model.rating`（QAbstractListModel dataChanged 驱动），非函数快照模式，无需改动。

### B 组：审阅模式切换动效（消除「闪一下」）

- **改动文件**：`qml/components/CrossfadeImage.qml`、`qml/components/ReviewMode.qml`
- **行为变化**：
  - B1「先立后破」：切换照片时保留旧图层画面，新图 Ready 后 260ms 交叉淡入、淡入完成才清旧层——任何时刻至少一层可见（原实现立即清旧层导致空帧闪烁）；另加连按守卫，等待期间目标源再切换时旧目标就绪不提交，防错帧；
  - B2 loadingOverlay 仅在「无旧帧 && 低清缩略图未就绪」时显示骨架；
  - B3 400ms 内连续导航判定为快速连按：x/scale 动画 260ms→90ms；B5 侧面槽位 3D 角度动画直出（0ms）；
  - B4 虚化背景 backdropSource 只依赖 currentIndex，星标操作不再重建整张背景。
- **用户可见**：慢速/快速连按 ←→ 均无空帧、无骨架闪、无跳格残影；星标操作不再引起背景重建。

### C 组：更新检查器核验与加固

- **改动文件**：`src/Application/UpdateChecker.h/.cpp`、`src/main.cpp`
- **核验结论（C1~C4）**：
  - C1 资产名：`Pixora-<ver>-macOS-arm64.zip/.dmg`、`Pixora-<ver>-Windows-x64.zip` 与 `selectUpdateAsset` 规则逐字符一致；302 重定向已通过 `NoLessSafeRedirectPolicy` 处理 ✔；
  - C2 限流：API 403/超时自动切换 Atom 兜底源，最终失败显示真实错误（不静默吞）✔；
  - C3 Windows 安装替换：zip 热更新 staging（AppData/hotupdate）+ `apply-update.ps1`（等待进程退出→覆盖→重启，detached），脚本经 Start-Transcript 落盘日志 ✔；未做哈希校验（已知边界）；下载暂存目录为 DownloadLocation/PixoraUpdates（非 TempLocation，可接受）；
  - C4 版本比较：新增 `normalizeTagVersion` 统一处理 v 前缀、预发布后缀（1.5.0-rc.1→1.5.0）、构建号（1.5.0+build2→1.5.0）与非数字 tag（nightly→空）。
- **C5 链路日志**：检查→（Atom 兜底）→发现新版本→下载→保存→热更新准备→重启 全链路 qInfo/qWarning；`main.cpp` 安装消息处理器把日志落盘到 `AppData/pixora-log.txt`（超 1MB 截断），Windows 无控制台也可排查。
- **用户可见**：「检查更新」失败时能看到真实原因（限流/超时/404）；问题排查有日志文件可查。

### D 组：其他确认问题

- **改动文件**：`src/DataStorage/Database.h/.cpp`、`src/PhotoManager/PhotoLibrary.h/.cpp`、`qml/components/ReviewMode.qml`
- **D1**：`PhotoLibrary::applyRating/applyColor` 的 SQLite 同步写移出 GUI 线程（QtConcurrent + QFutureWatcher，模型先行更新、落库异步完成、失败仍走 errorOccurred）；`Database::database()` 为工作线程按「线程 id + 库路径」提供独立 SQLite 连接（连接名含 qHash(路径)，换库不命中过期连接）。
- **D2**：ReviewMode 槽位 `preloadForSlot` 增加 photoId 判重：星级变化（photoData 换对象但 id 相同）跳过重解码。
- **D3 核查结论**：星级/颜色在审阅内修改时**即时写 photos 表**（AppController::reviewSetRating 双写链路），confirm/exit 只持久化审阅状态与进度；resume 从 photos 表重读——机制成立，补测试证明（`resumeKeepsRating`）。

### 验证

- 全项目 **10 组测试类 72 用例 100% 通过**；新增 6 个用例：A 组 `ratingSnapshotSync`/`ratingSignalCounts`、C 组 `versionCompareExtended`/`tagNormalization`、D3 `resumeKeepsRating`、D1 `asyncPersistModelFirst`。
- macOS 本地构建通过；QML offscreen 启动零报错。
- **手工验证清单**（QML 行为，需实机）：① 审阅内改星 → 下方星级 Row 与主界面预览即时刷新；② 快速连按 ←→ 20 次：无空帧/骨架/跳格；③ 慢速单张：动画保持 260ms；④ 改星时背景不重建（背景虚化画面无跳变）。

---

# Pixora v1.4.1 发版说明

> 本轮核心：**Windows 任务栏图标与桌面快捷方式**、**关于页与弹窗按钮行重做**、**更新检查双通道兜底**、**RAW 全格式预览**、**预览星标联动与详细信息恢复**、**交互冗余清理**。
> 按标准结构组织：新增 / 修改 / 删除 / 优化 / 判定规则依据 / 安全边界 / 验证 / 隐私。

## 下载

| 平台 | 安装包 | 系统要求 |
|---|---|---|
| macOS | `Pixora-1.4.1-macOS-arm64.dmg` | macOS 14+，Apple Silicon |
| Windows | `Pixora-1.4.1-Windows-x64-Setup.exe`（推荐）或 `Pixora-1.4.1-Windows-x64.zip`（便携版） | Windows 10/11 x64 |

## 新增

- **Windows 图标资源**：编译期把 `.ico`（16/32/48/64/128/256 六种尺寸）与版本信息嵌入 `Pixora.exe`，任务栏、资源管理器、快捷方式不再显示默认空白图标；同时设置 AppUserModelID，任务栏可正确分组。
- **桌面快捷方式**：安装器默认勾选「创建桌面快捷方式」，显式写入 `{userdesktop}`（每用户桌面），图标取自 exe 内嵌图标；安装器自身也带图标。
- **更新检查双通道**：GitHub API 返回 403（限流）或网络异常时，自动切换到 `releases.atom`（无频率限制）获取最新版本，并按仓库资产命名规则推导下载地址。
- **RAW 全格式预览**：Qt 无通用 RAW 解码器，改为**提取 RAW 内嵌 JPEG 预览**（SOI/EOI 扫描取最大片段，应用内嵌 EXIF 方向），CR2/CR3/NEF/ARW/DNG/RAF 等在 Windows 与 macOS 均可出图；macOS 仍保留 Quick Look 兜底。
- **预览详细信息**：恢复并扩展「详细信息」区：尺寸、格式（含伴生 RAW）、大小、修改时间、完整路径。

## 修改

- **关于页与弹窗按钮行**：所有弹窗（设置 / 操作历史 / 审阅说明 / 提示 / 整理确认）的底部按钮改为主题化样式（深色底、圆角、主按钮高亮），不再出现 Basic 风格浅色按钮与深色界面割裂。
- **文件菜单样式**：文件菜单此前漏改，现与其他菜单统一（232px、圆角、悬停强调条）。
- **预览星标联动**：评级在审阅模式或批量操作中被修改后，右侧预览的星星实时刷新（监听模型 `dataChanged`）。
- **颜色标签**：未设置颜色标签时不再显示空心圆点（只显示已设置的标签色块），避免与选中态混淆。
- **审阅入口**：审阅菜单不再要求先选照片；**零选中时默认审阅当前文件夹全部照片**，并支持 `Esc` 清除选择。

## 删除

- 左侧栏「审阅模式」按钮（与菜单、快捷键 R 重复）。
- 空状态中的格式徽章行与过时路径栏文案（上一版已清理，本版再次核对）。

## 优化

- 预览面板信息层次：图片 → 评级/标签 → 详细信息 → EXIF，分区清晰。

## 判定规则依据

- 内嵌 JPEG 选取：扫描 `FF D8 FF` … `FF D9`，取字节长度最大的一段（相机内嵌预览通常是全尺寸或 ≥1024px）。
- 片段小于 1KB 视为无效（多为缩略图或误匹配），继续尝试下一种兜底。
- Atom 兜底仅在 API 失败时触发，且每次检查最多触发一次，避免重复请求。

## 安全边界

- 图标与版本信息只在编译期嵌入，不写注册表之外的位置；安装器只创建自身快捷方式。
- 读取 RAW 仅解析内嵌 JPEG，不修改原文件；文件大于 512MB 时跳过扫描以免内存峰值。
- Atom 兜底只读取公开仓库的发布源，不上传任何本地数据。

## 验证

- 全项目 **9 组测试类 59 用例 100% 通过**（新增 RAW 内嵌 JPEG 提取用例，用「伪容器 + 真 JPEG」构造验证）。
- 静态检查新增 9 项（Windows 资源脚本 / ico / 桌面快捷方式 / RAW 提取 / Atom 兜底 / 弹窗主题 / 详细信息 / 星标联动）。
- macOS 本地构建 + 启动 QML 零报错；双平台 CI 全链路通过。

## 隐私

- 检查更新仅在用户点击时发起，仅访问公开 Releases 接口或其 Atom 源。
- RAW 解析、图标渲染全部本地完成。

## 已知说明

- 若 Windows 上仍看到旧图标，是系统图标缓存导致：注销/重启，或执行 `ie4uinit.exe -show` 刷新缓存。
- 桌面快捷方式需要安装时勾选「创建桌面快捷方式」（现已默认勾选）；若安装时取消了，可从开始菜单拖到桌面。
