# Pixora 元数据存储设计

> 文件名沿用旧称以便旧链接不断。**v1.6 起 Pixora 不再使用数据库**：星级、颜色标签与审阅状态以照片文件的 XMP 为唯一权威来源；会话进度与操作历史存 JSON；内存只维护「路径 ↔ id」索引。旧 `pixora.sqlite3` 仅做一次性只读迁移，迁移成功后删除。

## 1. 三层存储职责

| 层 | 存储位置 | 内容 | 实现 |
|---|---|---|---|
| 权威元数据 | 照片文件本身 | 星级、颜色标签、审阅状态 | `src/DataStorage/XmpMetadata.cpp` |
| 会话与历史 | 应用数据目录 JSON | 审阅会话 / 进度、文件操作记录 | `state.json` / `history.json`，`MetadataStore` |
| 运行时索引 | 内存 | `id ↔ path`、尺寸、EXIF、筛选字段 | `QHash<QString, PhotoRecord>` + `QMutex` |

照片 `id` 仍是稳定身份：规范化路径 + 大小 + 修改时间的摘要；同名但内容或时间不同的文件不会互相覆盖。

## 2. XMP 字段

| 字段 | 命名空间 | 取值 | 说明 |
|---|---|---|---|
| `xmp:Rating` | Adobe 标准 | 0～5 | 星级，Lightroom Classic / 像素蛋糕按此读取 |
| `xmp:Label` | Adobe 标准 | 标准枚举 | 颜色标签，供其他软件识别 |
| `pixora:ColorIndex` | 私有 | 0～6 | 颜色标签精确值：0 无 / 1 红 / 2 橙 / 3 黄 / 4 绿 / 5 蓝 / 6 紫 |
| `pixora:ReviewState` | 私有 | 0 / 1 / 2 | 待定 / 保留 / 剔除；只写私有命名空间，避免污染其他软件 |

写入时会先提取已有 XMP packet，只替换本软件负责的属性，保留第三方字段；不存在则生成标准 packet。

## 3. 写入策略：内嵌 vs sidecar

| 格式 | 写入方式 | 实现 |
|---|---|---|
| JPEG / PNG / TIFF / DNG | 写进原文件的 XMP 元数据块，**不动图像像素** | JPEG 按 marker 遍历删旧 APP1 XMP 再插入；PNG iTXt（`XML:com.adobe.xmp`，CRC32）；TIFF / DNG 追加 IFD0 tag `0x02BC` 并改头指针 |
| RAW（ARW / NEF / CR2 / CR3 / RAF / ORF / RW2 / PEF / SRW / CRW / NRW）与 HEIC / HEIF | 同目录 `<basename>.xmp` sidecar，Lightroom Classic 约定 | `QSaveFile` 原子写入 |

所有写入都走「临时文件 + 原子替换」，失败不破坏原文件，并保留原权限。读取时优先 sidecar，其次原文件内嵌 XMP。

## 4. JSON 文件

应用数据目录：

| 平台 | 路径 |
|---|---|
| macOS | `~/Library/Application Support/Pixora/` |
| Windows | `%APPDATA%/Pixora/` |

- `state.json`：审阅会话（来源文件夹、队列、每张照片状态、当前位置、是否完成）。`sessionPhotos()` 返回实时记录而非会话快照，避免暂停后星级显示旧值。
- `history.json`：文件操作记录（copy / move / rename / custom、源路径、目标路径、是否成功、失败原因、时间）。
- `pixora-log.txt`：运行日志，超过 1MB 自动截断。

缩略图与预览缓存位于平台缓存目录（`~/Library/Caches/Pixora/thumbnails/`、`%LOCALAPPDATA%/Pixora/cache/`），删除后不影响照片本身。

## 5. 旧库迁移与清理

`Database` 类保留为兼容层，`open()` 只调用 `MetadataStore::initialize()`。初始化流程：

1. 若存在旧 `pixora.sqlite3`，用唯一连接名 `pixora-legacy-<hash>` **只读**打开，读取旧的 photos / review / history 记录。
2. 把旧记录转成 XMP 写入或 JSON 状态；迁移成功后才删除 `pixora.sqlite3`、其 `-wal` / `-shm` 以及 `PixoraUpdates/*.part` 半成品。
3. 迁移失败时保留旧库并给出提示，不覆盖现有文件元数据。

## 6. 数据一致性规则

1. **文件 XMP 是星级 / 颜色的唯一权威**：扫描合并时禁止用内存索引覆盖文件 XMP，其他软件改的星级必须被读到。
2. **改「当前照片」的星级 / 颜色必须补发 `cursorChanged`**，否则预览区仍显示旧值。
3. **审阅与评级独立**：剔除只写 `pixora:ReviewState`，不改星级，更不删除磁盘文件。
4. **批量写入原子化**：XMP 单文件原子替换，JSON 整份写入；不在 UI 线程做重活。
5. **不写死路径**：所有路径由 `PlatformAdapter::appDataDir()/cacheDir()` 提供，不在业务代码里拼字符串。
