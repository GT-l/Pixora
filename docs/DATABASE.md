# Pixora 数据库设计

引擎：SQLite（Qt QSQLITE 驱动），WAL 模式，`synchronous=NORMAL`，`foreign_keys=ON`。
`PRAGMA user_version = 1` 表示当前 schema 版本；`Database::migrate()` 按顺序升级。

## 表结构

### `folders` — 文件夹信息

| 字段 | 类型 | 说明 |
|---|---|---|
| id | INTEGER PK AUTOINCREMENT | |
| path | TEXT UNIQUE NOT NULL | 绝对路径 |
| name | TEXT NOT NULL | 显示名 |
| favorite | INTEGER DEFAULT 0 | 收藏状态 |
| last_visited | TEXT | 最近访问时间 |
| created_at | TEXT NOT NULL | |

### `photos` — 照片元数据（原始文件永不修改）

| 字段 | 类型 | 说明 |
|---|---|---|
| id | TEXT PK | 稳定身份：规范化路径 + 大小 + 修改时间的 SHA1 |
| path | TEXT UNIQUE NOT NULL | 绝对路径 |
| file_name | TEXT NOT NULL | 文件名 |
| format | TEXT NOT NULL | JPEG/PNG/HEIC/... |
| file_size | INTEGER | 字节 |
| width / height | INTEGER | 像素 |
| modified / captured | TEXT | ISO 日期 |
| rating | INTEGER DEFAULT 0 | 0～5 星 |
| color_label | INTEGER DEFAULT 0 | 0 无 / 1 红 / 2 橙 / 3 黄 / 4 绿 / 5 蓝 / 6 紫 |
| review_state | INTEGER DEFAULT 0 | 0 Pending / 1 Kept / 2 Rejected |
| exif_json | TEXT | EXIF JSON |
| updated_at | TEXT NOT NULL | |

索引：`idx_photos_rating`, `idx_photos_color`, `idx_photos_state`, `idx_photos_folder`。

### `review_sessions` — 审阅会话

| 字段 | 类型 | 说明 |
|---|---|---|
| id | INTEGER PK AUTOINCREMENT | |
| started_at / finished_at | TEXT | ISO 时间 |
| current_index | INTEGER | 当前照片位置 |
| total | INTEGER | 队列总数 |
| source_folder | TEXT | 来源文件夹 |
| finished | INTEGER DEFAULT 0 | 是否已完成 |

### `review_items` — 审阅队列与每张照片状态

| 字段 | 类型 | 说明 |
|---|---|---|
| session_id | INTEGER | FK → review_sessions(id) ON DELETE CASCADE |
| photo_id | TEXT | 照片 ID |
| position | INTEGER | 队列位置 |
| state | INTEGER DEFAULT 0 | 0 Pending / 1 Kept / 2 Rejected |

主键 `(session_id, photo_id)`；索引 `idx_review_items_session(session_id, position)`。

### `operation_history` — 文件操作记录

| 字段 | 类型 | 说明 |
|---|---|---|
| id | INTEGER PK AUTOINCREMENT | |
| kind | TEXT | copy / move / rename / custom |
| source / target | TEXT | 路径 |
| success | INTEGER | 是否成功 |
| error | TEXT | 失败原因 |
| created_at | TEXT | ISO 时间 |

索引 `idx_history_created`。

## 数据一致性规则

1. **审阅状态与评级/标签独立**：分别存 `review_state` 与 `rating`/`color_label`，互不覆盖。
2. **剔除不删除**：`Rejected` 只改 `review_state`，不从 `photos` 删除记录，更不删除磁盘文件。
3. **事务批量写入**：`upsertBatch`、`setRatingBatch`、`setColorLabelBatch`、会话保存全部包在事务里。
4. **迁移保护**：`user_version` 低于当前版本时按序执行 `migrate()`，不破坏已有数据。
5. **文件身份**：扫描时以 `fileIdentity()` 为 `id`；同名但内容/时间不同的文件不会互相覆盖。
