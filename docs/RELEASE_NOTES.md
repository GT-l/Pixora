# Pixora v1.0.0 发版说明

> 双平台首发。按标准结构组织：新增 / 修改 / 删除 / 优化 / 判定规则依据 / 安全边界 / 验证 / 隐私。

## 下载

| 平台 | 安装包 | 系统要求 |
|---|---|---|
| macOS | `Pixora-1.0.0-macOS-arm64.dmg` | macOS 14+，Apple Silicon |
| Windows | `Pixora-1.0.0-Windows-x64.zip` | Windows 10/11 x64，解压后运行 `Pixora/Pixora.exe` |

## 新增了什么

- 完整分层架构：Application / FileSystem / ImageEngine / ReviewEngine / PhotoManager / Organization / DataStorage / PlatformAdapter / UI。
- 文件夹扫描与照片浏览：异步枚举，列表 / 缩略图视图，16 种图片格式。
- **Review Mode（审阅模式）**：环绕式布局、平滑动画、键盘全流程、状态统计、会话保存与恢复。
- 0～5 星评级与 7 色颜色标签，单张 / 批量 / 审阅后批量标记。
- 组合筛选（星级 / 颜色 / 格式 / 文件名 / 审阅状态）与一键清除。
- 分类整理（按星级 / 颜色 / 审阅结果）与冲突处理、操作历史。
- 图片异步解码、EXIF Orientation、内存 LRU + 磁盘缩略图缓存、相邻预加载、过期任务取消。
- EXIF 信息展示（相机、镜头、焦距、光圈、快门、ISO、时间、GPS）。
- 双平台适配（Finder/回收站、应用目录、Cmd/Ctrl）。
- GitHub Actions 双平台构建 + 单元测试 + Release 自动发版。
- **自动更新**：关于页「检查更新 / 立即更新」按钮，读取公开 Releases、比较版本、下载当前平台安装包并引导安装。

## 修改了什么

- 无历史版本，本次为 v1.0.0 首发。

## 删除了什么

- 无。本版没有删除任何用户功能。

## 优化了什么

- 审阅模式只创建 5 个视觉对象，不一次性加载全部原图。
- 首屏仅预热 60 张缩略图。
- SQLite WAL + 索引。

## 判定规则依据

- 审阅剔除 ≠ 硬盘删除：剔除只写 `review_state = Rejected` 并移出本次队列。
- 默认复制、禁止静默覆盖：分类整理默认 `copy`，重名默认 `AutoRename`，`Overwrite` 需二次确认。
- 状态唯一来源：评级 / 标签 / 审阅状态仅存 C++ + SQLite，QML 不维护第二套状态。
- 平台差异隔离：全部走 PlatformAdapter。

## 安全边界

- 不修改原始照片像素与 EXIF。
- 删除走系统废纸篓 / 回收站，不永久删除。
- 不支持的格式显示明确错误，不崩溃、不伪造图片。
- 数据库与原始照片分离，不上传数据。

## 验证

- 本 Release 关联的 Actions run 包含双平台构建与单元测试结果。
- 失败时下载 `build-log-macos` / `build-log-windows` artifact。

## 隐私

- 照片、评级、标签、审阅会话全部只存本机；应用不联网、不收集信息。
