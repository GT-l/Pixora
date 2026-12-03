# Pixora 构建说明

## 1. 环境要求

| 项 | 要求 |
|---|---|
| 编译器 | C++17（macOS Apple Clang 14+ / Windows MSVC 2022） |
| Qt | 6.9.x（Core, Gui, Qml, Quick, QuickControls2, Sql, Concurrent, Svg, imageformats 插件） |
| CMake | ≥ 3.21 |
| 构建工具 | Ninja（推荐）或 Xcode / Visual Studio |
| 系统 | macOS 14+（Apple Silicon）/ Windows 10/11 x64 |

## 2. 安装 Qt

### macOS（Homebrew）

```bash
brew install qt@6 cmake ninja
export CMAKE_PREFIX_PATH="$(brew --prefix qt@6)"
```

### Windows（Qt 官方在线安装器 / aqt）

```powershell
pip install aqtinstall
aqt install-qt windows desktop 6.9.3 win64_msvc2019_64 -m qtimageformats qtsvg
aqt install-tool windows desktop tools_cmake
set CMAKE_PREFIX_PATH=C:\Qt\6.9.3\msvc2019_64
```

## 3. 构建

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

macOS 产物：`build/src/Pixora.app`
Windows 产物：`build/src/Pixora.exe`

## 4. 测试

```bash
ctest --test-dir build --output-on-failure
# 或直接运行
./build/tests/pixora-tests
```

同一套业务单元测试在 macOS 与 Windows 上运行；不允许只在一个平台测试后宣称跨平台完成。

## 5. 打包

### macOS

```bash
$(brew --prefix qt@6)/bin/macdeployqt build/src/Pixora.app -dmg -qmldir=qml
# → build/src/Pixora.dmg
```

### Windows

在 MSVC Developer Prompt 中：

```powershell
windeployqt --release --qmldir qml --dir release\Pixora build\src\Pixora.exe
7z a Pixora-1.0.0-Windows-x64.zip release\Pixora
```

## 6. CI 发版

push 到 `main` 触发 `.github/workflows/build.yml`：

- `verify`：静态一致性检查（`scripts/verify_v1_0_0.py`）
- `build-macos`：Qt 6.9.3 arm64 + Ninja + ctest + macdeployqt → `.dmg`
- `build-windows`：Qt 6.9.3 MSVC + Ninja + ctest + windeployqt → `.zip`
- `release`：下载双平台 artifact，创建/覆盖 `v1.0.0` GitHub Release

失败时从 Actions run 下载 `build-log-macos` / `build-log-windows` artifact。

## 7. 数据库

首次启动时在平台应用数据目录创建 `pixora.sqlite3`：

- macOS：`~/Library/Application Support/Pixora/pixora.sqlite3`
- Windows：`%APPDATA%/Pixora/pixora.sqlite3`

缩略图缓存位于平台缓存目录，可用 `App` 设置清除（后续版本提供 UI）。
