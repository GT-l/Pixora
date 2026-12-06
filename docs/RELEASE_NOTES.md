# Pixora 发版说明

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
