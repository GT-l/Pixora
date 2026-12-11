# Pixora 架构设计

## 1. 设计原则

1. **一套代码、两个平台**：macOS 与 Windows 共享同一份业务源码、同一套 XMP + JSON 元数据存储、同一套 QML 基础结构；平台专用代码集中在 `PlatformAdapter`。
2. **C++ 是唯一业务状态来源**：审阅状态、评级、颜色标签、分类规则只存在于 C++，并持久化到文件 XMP；QML 只做展示、动画、交互、页面切换、数据绑定。
3. **分层模块化**：模块之间通过明确接口通信，禁止跨层直接改文件或绕过 `MetadataStore` / `XmpMetadata`。
4. **异步优先**：所有耗时操作（扫描、解码、缓存写入、文件操作）在后台线程执行，UI 线程不执行耗时操作。

## 2. 模块划分

| 模块 | 职责 | 关键类 |
|---|---|---|
| Application | 应用装配、QML 门面 | `AppController` |
| FileSystem | 文件夹扫描、文件枚举/复制/移动/废纸篓、身份识别 | `FileScanner`, `FileOperations`, `FolderTreeModel` |
| ImageEngine | 统一解码、缩略图/预览、内存与磁盘缓存、EXIF | `ImageCache`, `ImageDecodeTask`, `ExifReader` |
| ReviewEngine | 审阅会话/队列/状态/进度/持久化/恢复 | `ReviewEngine` |
| PhotoManager | 照片元数据模型、评级/标签、组合筛选 | `PhotoLibrary`, `FilterModel` |
| Organization | 分类、批量复制/移动、冲突处理、操作历史 | `Organizer` |
| DataStorage | XMP 读写、内存索引、JSON 会话/历史、旧库一次性迁移 | `XmpMetadata`, `MetadataStore`, `Database`（兼容层）, `*Repository` |
| PlatformAdapter | 文件夹选择、废纸篓、应用目录、快捷键、文件管理器 | `MacPlatformAdapter`, `WindowsPlatformAdapter` |
| UI | QML 展示层 | `main.qml`, `ReviewMode.qml`, ... |

## 3. 数据流

```
用户操作 (QML)
  → AppController (Q_INVOKABLE)
    → 业务模块 (C++)
      → Repository → XMP（照片文件） / JSON（会话、历史）
      → FileScanner / ImageCache / Organizer (异步)
  → Qt signal → QML 属性绑定刷新
```

## 4. ReviewEngine 状态机

```
            ┌──────────────────────────────┐
            │                              │
        start()                         setState()
            │                              │
            ▼                              │
     ┌─────────────┐   keep()/↓   ┌──────────────┐
     │   Pending   │ ───────────▶ │    Kept      │
     │  待审阅      │ ◀─────────── │   已保留      │
     └──────┬──────┘  setState()  └──────────────┘
            │ reject()/↑
            ▼
     ┌──────────────┐
     │   Rejected   │  从队列移除，但原始文件不动
     │   已剔除      │
     └──────────────┘
```

- `reject()` 把 `Rejected` 写入该照片的 XMP 私有字段并从 `m_queue` 移除，**不调用任何文件删除**。
- `keep()` 把 `Kept` 写入 XMP 并前进；保留与未操作是不同状态。
- `setState(row, state)` 允许返回上一张后修改结果。
- `exit()` 保存 `current_index` 到 `state.json`，`resume()` 从会话恢复队列 / 状态 / 进度，并用实时记录覆盖会话快照，防止恢复后星级显示旧值。
- `confirm()` 把会话状态批量写回各照片的 XMP 并标记会话完成。

## 5. 图片加载管线

```
PhotoLibrary / ReviewEngine 请求
  → ImageCache::requestThumbnail / requestPreview
    ├─ 内存 LRU 命中 → imageReady
    ├─ 磁盘缓存命中 → 缩放 → imageReady
    └─ ImageDecodeTask (QThreadPool)
         ├─ QImageReader::setAutoTransform(true)  处理 EXIF Orientation
         ├─ 缩略图先 setScaledSize 避免全量解码
         └─ generation 校验 → 过期任务丢弃（不允许旧照片覆盖当前照片）
```

- 审阅模式预加载当前 ±2 张相邻照片的缩略图；只创建 5 个视觉对象。
- 缓存容量：内存默认 256MB（LRU），磁盘默认 512MB（超限按修改时间淘汰）。

## 6. 平台差异

| 能力 | macOS | Windows |
|---|---|---|
| 废纸篓 | `QFile::moveToTrash`（NSFileManager，不走 AppleScript） | `SHFileOperationW` + `FOF_ALLOWUNDO` |
| 文件管理器 | LaunchServices `open -R` | Explorer `/select,` |
| 应用数据目录 | `~/Library/Application Support/Pixora` | `%APPDATA%/Pixora` |
| 缓存目录 | `~/Library/Caches/Pixora` | `%LOCALAPPDATA%/Pixora/cache` |
| 快捷键修饰键 | ⌘ (Cmd) | Ctrl |
| 安装包 | `.dmg` (macdeployqt) | `.zip` (windeployqt) + Inno Setup 安装器 |

## 7. 线程模型

- **UI 线程**：QML 渲染、AppController 信号分发、模型更新。
- **扫描线程**：`QtConcurrent::run(FileScanner::doScan)`，支持取消。
- **解码线程池**：`QThreadPool`（`idealThreadCount()/2`），任务带 generation 取消机制。
- **元数据存储**：`MetadataStore` 主线程内存索引（`QHash` + `QMutex`），Repository 同步转调；XMP 原子写盘，JSON 会话 / 历史存储。

## 8. 性能约束

- 100 / 1000 / 5000 / 10000 张照片规模下：异步扫描、缩略图缓存、按需高分辨率加载、任务优先级与取消、防止重复解码、缓存容量限制。
- 审阅模式只创建有限数量视觉对象，不允许一次性加载全部原图。
- 长时间运行不允许内存持续无限增长。

## 9. 元数据存储（v1.6 起无数据库）

- **唯一权威**：照片文件的 XMP。`xmp:Rating`（0～5）为星级，`xmp:Label` + `pixora:ColorIndex` 为颜色标签，`pixora:ReviewState` 为审阅状态；Lightroom Classic 与像素蛋糕按 Adobe 标准读取星级。
- **写入位置**：JPEG / PNG / TIFF / DNG 写进原文件的 XMP 段（不动像素）；RAW / HEIC 等写同目录 `<basename>.xmp` sidecar。写入均为临时文件 + 原子替换，保留原有第三方字段。
- **扫描回填**：扫描阶段从文件 XMP 读回星级 / 颜色 / 审阅状态，禁止用内存索引覆盖文件值。
- **JSON 状态**：应用数据目录 `state.json` 存审阅会话与进度，`history.json` 存操作历史与失败原因。
- **旧库迁移**：仅首次启动时只读迁移旧 `pixora.sqlite3`，成功后删除库文件及 WAL / SHM 与更新半成品；此后不再依赖 SQLite。
- **主题色**：`QSettings(ui/accent)` 保存，QML 侧 `PixoraTheme` 统一派生 hover / soft / onAccent，业务代码不硬编码强调色。
