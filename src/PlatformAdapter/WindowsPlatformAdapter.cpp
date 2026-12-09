#include "WindowsPlatformAdapter.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace pixora {
namespace {
QString hotUpdateRoot()
{
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                            .filePath(QStringLiteral("hotupdate"));
    QDir().mkpath(dir);
    return dir;
}

// PowerShell 单引号转义：内部单引号写成两个单引号
QString quotePs(const QString &path)
{
    QString escaped = QDir::toNativeSeparators(path);
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QStringLiteral("'") + escaped + QStringLiteral("'");
}
} // namespace

QString WindowsPlatformAdapter::platformName() const { return QStringLiteral("Windows"); }

QString WindowsPlatformAdapter::appDataDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString WindowsPlatformAdapter::cacheDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    return dir;
}

QString WindowsPlatformAdapter::databasePath() const
{
    return QDir(appDataDir()).filePath(QStringLiteral("pixora.sqlite3"));
}

QString WindowsPlatformAdapter::thumbnailDir() const
{
    const QString dir = QDir(cacheDir()).filePath(QStringLiteral("thumbnails"));
    QDir().mkpath(dir);
    return dir;
}

Error WindowsPlatformAdapter::moveToTrash(const QString &path) const
{
#ifdef Q_OS_WIN
    const QFileInfo fi(path);
    if (!fi.exists()) return Error::io(QStringLiteral("文件不存在：%1").arg(path));

    // SHFileOperationW + FOF_ALLOWUNDO：走 Windows 回收站，不永久删除。
    const QString native = QDir::toNativeSeparators(fi.absoluteFilePath());
    const int bufferSize = native.size() + 2;
    wchar_t *buffer = new wchar_t[bufferSize]();
    native.toWCharArray(buffer);
    buffer[native.size()] = L'\0';
    buffer[native.size() + 1] = L'\0';

    SHFILEOPSTRUCTW op = {};
    op.hwnd = nullptr;
    op.wFunc = FO_DELETE;
    op.pFrom = buffer;
    op.pTo = nullptr;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    const int result = SHFileOperationW(&op);
    delete[] buffer;
    if (result != 0 || op.fAnyOperationsAborted)
        return Error::io(QStringLiteral("移入回收站失败（错误码 %1）：%2").arg(result).arg(path));
    return Error::ok();
#else
    Q_UNUSED(path)
    return Error::io(QStringLiteral("当前平台不支持 Windows 回收站接口"));
#endif
}

Error WindowsPlatformAdapter::prepareHotUpdate(const QString &packagePath) const
{
    // 热更新：解压 zip 到 staging 并生成替换脚本。
    // per-user 安装目录（{localappdata}\Programs\Pixora）无需管理员权限。
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!QFileInfo(QDir(appDir).filePath(QStringLiteral("Pixora.exe"))).isFile())
        return Error::io(QStringLiteral("未找到当前安装目录，热更新不可用"));

    const QString stagingRoot = hotUpdateRoot();
    QString stagedRoot;
    return buildUpdateScript(stagingRoot, packagePath, appDir, &stagedRoot);
}

Error WindowsPlatformAdapter::buildUpdateScript(const QString &stagingRoot, const QString &packagePath,
                                                const QString &appDirPath, QString *stagedRootOut)
{
    const QFileInfo fi(packagePath);
    if (!fi.exists()) return Error::io(QStringLiteral("更新包不存在：%1").arg(packagePath));
    if (fi.suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) != 0)
        return Error::io(QStringLiteral("热更新需要 zip 更新包：%1").arg(packagePath));
    if (!QFileInfo(QDir(appDirPath).filePath(QStringLiteral("Pixora.exe"))).isFile())
        return Error::io(QStringLiteral("目标目录不含 Pixora.exe：%1").arg(appDirPath));

    // staging 每次清空重建，避免残留旧版本文件
    QDir(stagingRoot).removeRecursively();
    const QString staging = QDir(stagingRoot).filePath(QStringLiteral("staging"));
    if (!QDir().mkpath(staging))
        return Error::io(QStringLiteral("无法创建更新目录：%1").arg(staging));

    // 同步解压（zip 通常 60-70MB，等待上限 5 分钟）
    QProcess proc;
    proc.start(QStringLiteral("powershell.exe"),
               { QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                 QStringLiteral("-Command"),
                 QStringLiteral("Expand-Archive -LiteralPath %1 -DestinationPath %2 -Force")
                     .arg(quotePs(fi.absoluteFilePath()), quotePs(staging)) });
    if (!proc.waitForStarted(10000) || !proc.waitForFinished(300000) ||
        proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return Error::io(QStringLiteral("解压更新包失败：%1")
                             .arg(QString::fromUtf8(proc.readAllStandardError().left(200))));
    }

    // 递归定位解压出的 Pixora.exe，取其所在目录为新版根目录
    QString stagedRoot;
    QDirIterator it(staging, { QStringLiteral("Pixora.exe") }, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        stagedRoot = QFileInfo(it.next()).absolutePath();
        break;
    }
    if (stagedRoot.isEmpty())
        return Error::io(QStringLiteral("更新包内未找到 Pixora.exe，包可能已损坏"));

    // 生成替换脚本：等待当前进程退出 → 覆盖安装目录 → 重启
    const QString scriptPath = QDir(stagingRoot).filePath(QStringLiteral("apply-update.ps1"));
    const QString logPath = QDir(stagingRoot).filePath(QStringLiteral("apply-update.log"));
    QString script;
    script += QStringLiteral("$appDir   = %1\n").arg(quotePs(appDirPath));
    script += QStringLiteral("$staged   = %1\n").arg(quotePs(stagedRoot));
    script += QStringLiteral("$log      = %1\n").arg(quotePs(logPath));
    script += QStringLiteral("Start-Transcript -Path $log -Append | Out-Null\n");
    script += QStringLiteral("Write-Output \"apply update start\"\n");
    // 等待当前进程退出（最多 60 秒）
    script += QStringLiteral("$proc = Get-Process -Name Pixora -ErrorAction SilentlyContinue\n");
    script += QStringLiteral("if ($proc) { $proc.WaitForExit(60000) | Out-Null; Start-Sleep -Seconds 1 }\n");
    // 覆盖安装目录
    script += QStringLiteral("Copy-Item -Path (Join-Path $staged '*') -Destination $appDir -Recurse -Force\n");
    script += QStringLiteral("Write-Output \"copied new files\"\n");
    // 覆盖 exe 后资源管理器仍会用旧图标缓存（快捷方式 / 任务栏显示上一版图标），
    // ie4uinit -show 让外壳重新读取图标；失败不影响启动。
    script += QStringLiteral("try { Start-Process -FilePath 'ie4uinit.exe' -ArgumentList '-show' -NoNewWindow -Wait -ErrorAction SilentlyContinue } catch { }\n");
    script += QStringLiteral("Start-Process (Join-Path $appDir 'Pixora.exe')\n");
    script += QStringLiteral("Stop-Transcript | Out-Null\n");

    QFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error::io(QStringLiteral("无法写入更新脚本：%1").arg(scriptPath));
    scriptFile.write(script.toUtf8());
    scriptFile.close();

    if (stagedRootOut) *stagedRootOut = stagedRoot;
    return Error::ok();
}

Error WindowsPlatformAdapter::restartToUpdate() const
{
    const QString scriptPath = QDir(hotUpdateRoot()).filePath(QStringLiteral("apply-update.ps1"));
    if (!QFileInfo::exists(scriptPath))
        return Error::io(QStringLiteral("更新尚未就绪"));
    if (!QProcess::startDetached(QStringLiteral("powershell.exe"),
                                 { QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"),
                                   QStringLiteral("Bypass"), QStringLiteral("-File"),
                                   QDir::toNativeSeparators(scriptPath) }))
        return Error::io(QStringLiteral("无法启动更新脚本"));
    return Error::ok();
}

bool WindowsPlatformAdapter::hotUpdateSupported() const
{
    // 安装目录可写即可热更新；per-user 安装（{localappdata}\Programs\Pixora）满足条件
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString marker = QDir(appDir).filePath(QStringLiteral("pixora-write-test.tmp"));
    QFile file(marker);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.remove();
    return true;
}

void WindowsPlatformAdapter::revealInFileManager(const QString &path) const
{
    if (path.isEmpty()) return;
#ifdef Q_OS_WIN
    // 选中文件：explorer /select,<path>
    const QString native = QDir::toNativeSeparators(path);
    const QString arg = QStringLiteral("/select,%1").arg(native);
    auto result = ::ShellExecuteW(nullptr, L"open", L"explorer.exe",
                                  reinterpret_cast<const wchar_t *>(arg.utf16()),
                                  nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<qintptr>(result) <= 32)
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

QString WindowsPlatformAdapter::folderPickerTitle() const { return QStringLiteral("选择照片文件夹"); }
QString WindowsPlatformAdapter::keyModifierName() const { return QStringLiteral("Ctrl"); }

} // namespace pixora
