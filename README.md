# Pixora

**跨平台专业照片管理软件（macOS + Windows）** — 以 Adobe Bridge 风格 **Review Mode（审阅模式）** 为核心的照片浏览、审阅、评级、标记、筛选与分类整理工具。

- 版本：**v1.0.0**
- 技术栈：C++17 / Qt 6.9.3 / Qt Quick + QML / CMake / SQLite / Qt Concurrent + QThreadPool
- 仓库：<https://github.com/GT-l/Pixora>
- 发版：push 到 `main` 自动触发 GitHub Actions，同时构建 macOS 与 Windows 并发布到 Releases

---

## 1. 当前版本下载

| 平台 | 安装包 | 系统要求 |
|---|---|---|
| macOS | `Pixora-1.0.0-macOS-arm64.dmg` | macOS 14+，Apple Silicon |
| Windows | `Pixora-1.0.0-Windows-x64.zip` | Windows 10/11 x64，解压后运行 `Pixora/Pixora.exe` |

> 本次构建未做 Apple 签名与公证。macOS 首次打开若提示「无法验证开发者」，右键 → 打开即可。

---

## 2. 核心工作流

打开照片文件夹 → 多选照片 → 进入审阅模式 → 键盘快速切换与剔除 → 保留满意的照片 → 评级和颜色标记 → 按标记自动分类到不同文件夹。

### 2.1 审阅模式（核心功能）

- Adobe Bridge 风格**环绕式照片排列**：中央照片最大，两侧逐渐缩小，深色背景，平滑空间位移动画。
- 只创建当前照片附近的 **5 个视觉对象**，不一次性加载全部原图；相邻照片预加载。
- 键盘交互：

  | 按键 | 行为 |
  |---|---|
  | `←` / `→` | 上一张 / 下一张（边界不越界） |
  | `↑` | 从审阅队列**剔除**当前照片（**不删除原始文件**） |
  | `↓` | **明确保留**当前照片并前进（保留与未操作是不同状态） |
  | `Enter` | 确认审阅结果 |
  | `Esc` | 退出审阅但**保留进度**，可随时恢复 |
  | `1`–`5` / `0` | 当前照片星级 / 取消评级 |
  | `H` | 隐藏/显示快捷键提示 |

- 审阅状态（Pending / Kept / Rejected）与星级、颜色标签**完全独立**，C++ 是唯一状态来源，QML 不维护第二套状态。
- 审阅会话与进度保存到 SQLite；误按 Esc 不丢失审阅过程。

### 2.2 照片浏览

- 左侧文件夹树、中间列表/缩略图视图、右侧大图预览与 EXIF。
- 异步文件夹扫描（QtConcurrent），大目录不阻塞 UI。
- 支持格式：JPEG / PNG / HEIC / HEIF / TIFF / WEBP / GIF / BMP / DNG / CR2 / CR3 / NEF / ARW / RAF。
- 不支持的格式显示明确错误，不崩溃、不伪造图片。

### 2.3 评级、标签、筛选与整理

- 0～5 星评级、7 种颜色标签，支持单张 / 多选批量 / 审阅结束后批量。
- 组合筛选：星级、颜色、格式、文件名、审阅状态多条件取交集，一键清除。
- 分类整理：按星级 / 颜色标签 / 审阅结果自动建文件夹，批量复制（默认）或移动（需确认）。
- 冲突处理：自动重命名（默认）/ 跳过 / 覆盖（二次确认）；禁止静默覆盖。
- 操作历史记录到 SQLite，失败原因可追溯。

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
│  DataStorage     Database / *Repository（SQLite）           │
├─────────────────────────────────────────────────────────────┤
│  PlatformAdapter MacPlatformAdapter / WindowsPlatformAdapter │
└─────────────────────────────────────────────────────────────┘
```

完整设计见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)、[`docs/DATABASE.md`](docs/DATABASE.md)。

---

## 4. 本地构建

前置：Qt 6.9.x（Core/Gui/Qml/Quick/Sql/Concurrent/QuickControls2/ImageFormats/Svg）、CMake 3.21+、Ninja、C++17 编译器。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/src/Pixora          # macOS
build\src\Pixora.exe        # Windows
```

详细见 [`BUILD.md`](BUILD.md)。

---

## 5. 发版流程

1. 本地 `git commit` → `git push origin main`
2. GitHub Actions 自动触发：静态一致性检查 → macOS/Windows 双平台构建 → 单元测试 → Artifacts → GitHub Release
3. 每次 push 会覆盖同名 `v1.0.0` Release 的资产，用户始终拿到最新构建
4. 构建失败时下载 artifact `build-log-macos` / `build-log-windows` 定位问题

工作流：[`.github/workflows/build.yml`](.github/workflows/build.yml)
发版说明：[`docs/RELEASE_NOTES.md`](docs/RELEASE_NOTES.md)

---

## 6. 自动更新

「关于 Pixora」对话框提供自动更新：

1. 点击 **检查更新** → 读取公开的 GitHub Releases（`releases/latest`）。
2. 若有新版本，显示版本号与发布说明，点击 **立即更新** 下载当前平台的安装包。
3. macOS 打开 `.dmg` 由用户拖入「应用程序」；Windows 解压 `.zip` 并打开目录，关闭旧版后复制新文件。
4. 只在用户主动点击时联网；不后台偷偷上传任何数据。

## 7. 测试

```bash
ctest --test-dir build --output-on-failure
```

覆盖：数据库 schema/CRUD/事务、审阅状态机（保留/剔除/恢复/反转）、文件扫描/复制/冲突、图片解码与缓存、评级标签持久化、组合筛选、分类整理与静默覆盖防护。同一套测试在 macOS 与 Windows 上运行。

---

## 8. 隐私与安全

- 照片、评级、标签、审阅会话全部只存本机 SQLite，不联网、不上传。
- 不修改原始照片像素与 EXIF；审阅剔除不删除原始文件。
- 删除走系统废纸篓 / 回收站，不永久删除。
- 冲突默认自动重命名，禁止静默覆盖。
