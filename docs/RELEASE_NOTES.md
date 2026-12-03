# Pixora v1.2.0 发版说明

> 本轮核心：**应用内热更新（双平台）**、**Windows 安装程序（Inno Setup）**、**热更新单元测试补齐**。

## v1.2.0 新增

- **应用内热更新**：关于页「检查更新 → 立即更新 → 重启并完成更新」三步完成，应用自动退出、替换自身并重启，全程无需拖拽安装包。
  - macOS：下载 zip → `ditto` 解压校验 → 生成替换脚本（等进程退出 → 替换 .app → ad-hoc 重签 → 清隔离 → 自动重启）。
  - Windows：下载 zip → PowerShell 解压校验 → 生成替换脚本（等进程退出 → 覆盖安装目录 → 自动重启）。
  - 降级策略：不支持热更新的运行环境（开发目录 / 目录不可写）自动回退为打开安装包手动安装。
- **Windows 安装程序**：`Pixora-1.2.0-Windows-x64-Setup.exe`（Inno Setup）。
  - per-user 安装到 `%LOCALAPPDATA%\Programs\Pixora`，**不需要管理员权限**——这是热更新能自动替换文件的前提。
  - 开始菜单 / 可选桌面快捷方式、完整卸载、自动清理热更新临时目录。
  - 便携版 ZIP 继续提供。
- **热更新测试**：新增 TestSelfUpdater（macOS 5 例 + Windows 2 例平台分支）与资产选择测试，覆盖脚本生成、路径转义、坏包拒绝、错误目标拒绝、开发环境降级。


> 本版聚焦：macOS 文件权限、审阅切换动画、审阅末尾继续方式、全局专业图标。
> 按标准结构组织：新增 / 修改 / 删除 / 优化 / 判定规则依据 / 安全边界 / 验证 / 隐私。

## 下载

| 平台 | 安装包 | 系统要求 |
|---|---|---|
| macOS | `Pixora-1.2.0-macOS-arm64.dmg` | macOS 14+，Apple Silicon |
| Windows | `Pixora-1.2.0-Windows-x64.zip` | Windows 10/11 x64，解压后运行 `Pixora/Pixora.exe` |

> macOS 请先把 Pixora 拖入「应用程序」再打开，不要直接从 DMG 运行。从只读 DMG 运行会触发 Gatekeeper App Translocation（路径随机化），可能导致系统反复询问文件访问权限。
> 首次打开若提示「无法验证开发者」，右键 → 打开即可；这是未做 Apple 公证的正常提示。

## 为什么每次都申请访问文件权限

排查结论（四个原因叠加）：

1. 自定义路径选择器直接拼接路径读取「桌面 / 文稿 / 下载」，绕过了 NSOpenPanel 的用户意图授权，触发 TCC 弹窗。
2. Info.plist 缺少 `NSDesktopFolderUsageDescription` / `NSDocumentsFolderUsageDescription` / `NSDownloadsFolderUsageDescription` 等用途说明。
3. 旧版移入废纸篓、「在访达中显示」通过 `osascript` 控制 Finder，额外触发「自动化 / 控制访达」授权。
4. 发布包为 ad-hoc 签名、未公证；TCC 以签名 / 路径识别应用，重新构建或从 DMG 运行（App Translocation）会被当成「新应用」，从而重新询问。项目此前也没有持久化 security-scoped bookmark。

本版修复：

- 「打开文件夹」主入口改为系统原生 NSOpenPanel（QML FolderDialog），用户选择即授权。
- 保留「导入文件夹（输入路径）」；读取被拒绝时给出明确提示，不再静默显示 0 张照片。
- Info.plist 补齐 TCC 用途说明、最小系统版本、摄影分类、高分辨率支持。
- 移入废纸篓改用 `QFile::moveToTrash`（NSFileManager），「在访达中显示」改用 `open -R`（LaunchServices），不再向 Finder 发送 AppleScript。
- 文档说明安装到「应用程序」可避免路径随机化。

仍存在的限制：没有 Apple Developer Program 就无法做 Developer ID 签名与公证，每次发布新构建后 macOS 仍可能要求重新确认一次权限。这是 TCC 与签名机制的结果。

## 新增了什么

- 审阅末尾行为设置：「在文件中循环」（默认）或「切换到下一个文件夹」，入口为「文件 → 设置…」或 `⌘,`。
- macOS 系统原生文件夹选择器入口。
- `CrossfadeImage` 双图层淡入淡出组件（中心 280ms、两侧 220ms）。
- 统一线性图标集（搜索、网格/列表、文件夹、播放、设置、刷新、历史、帮助、定位、星级等）。
- 单元测试新增 `nextWrapping` 审阅队列循环用例。

## 修改了什么

- 主界面按钮、菜单、空状态、侧边栏、预览栏、审阅模式全部替换为新图标。
- 审阅模式右键按钮在最后一张不再隐藏；`↓` 保留到末尾时同样按设置继续。
- 版本号 1.1.0 → 1.2.0。

## 删除了什么

- 移除通过 AppleScript 控制 Finder 的实现，改为系统原生 API。
- 未删除任何用户功能；原始照片仍永不修改、剔除仍不删除文件。

## 优化了什么

- 审阅模式仍只创建当前照片附近的 5 个视觉对象；双图层复用，不增加全量加载。
- 新图片异步解码完成后再过渡，避免闪白与硬切。
- 图标预渲染为 96px PNG 打包，不依赖字体图标或平台 SVG 插件。

## 判定规则依据

- 审阅剔除 ≠ 硬盘删除：只写 `review_state = Rejected` 并从本次队列移除。
- 「循环」只改变当前位置，不改变队列与审阅状态。
- 「下一个文件夹」按同级目录名称顺序查找下一个包含照片的文件夹；没有时给出状态提示。
- 设置由 C++ QSettings 持久化，QML 不维护第二套状态。
- 权限失败必须显式提示，不允许静默显示空列表。

## 安全边界

- 不修改原始照片像素与 EXIF；评级 / 标签仅存本地数据库。
- 删除走系统废纸篓 / 回收站，不永久删除。
- 不支持的格式显示明确错误，不崩溃、不伪造图片。
- 数据库与原始照片分离，不上传数据。

## 验证

- 本地 macOS arm64：CMake + Ninja Release 构建成功，`ctest` 100% 通过，静态一致性检查通过。
- 已用真实 HEIC 照片验证文件夹扫描、缩略图与审阅模式加载；Info.plist 已确认包含 TCC 用途说明。
- 本 Release 关联的 Actions run 包含双平台构建与单元测试结果；失败时下载 `build-log-macos` / `build-log-windows` artifact。

## 隐私

- 照片、评级、标签、审阅会话全部只存本机；应用不联网、不收集信息。
