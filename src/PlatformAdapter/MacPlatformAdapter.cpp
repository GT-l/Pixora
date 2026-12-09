#include "MacPlatformAdapter.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace pixora {
namespace {
// 从可执行文件路径推导 .app bundle 路径；非 bundle 环境（开发目录）返回空。
QString runningAppBundlePath()
{
    const QString exe = QCoreApplication::applicationFilePath();
    const int marker = exe.lastIndexOf(QStringLiteral(".app/Contents/MacOS/"));
    if (marker <= 0) return QString();
    return exe.left(marker + QStringLiteral(".app").size());
}

QString hotUpdateRoot()
{
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                            .filePath(QStringLiteral("hotupdate"));
    QDir().mkpath(dir);
    return dir;
}

// bash 单引号转义：路径用 '...' 包裹，内部单引号写成 '\''
QString quoteShell(const QString &path)
{
    QString escaped = path;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'") + escaped + QStringLiteral("'");
}
} // namespace

QString MacPlatformAdapter::platformName() const { return QStringLiteral("macOS"); }

QString MacPlatformAdapter::appDataDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString MacPlatformAdapter::cacheDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    return dir;
}

QString MacPlatformAdapter::databasePath() const
{
    return QDir(appDataDir()).filePath(QStringLiteral("pixora.sqlite3"));
}

QString MacPlatformAdapter::thumbnailDir() const
{
    const QString dir = QDir(cacheDir()).filePath(QStringLiteral("thumbnails"));
    QDir().mkpath(dir);
    return dir;
}

Error MacPlatformAdapter::moveToTrash(const QString &path) const
{
    // 使用系统 NSFileManager 的废纸篓实现（可恢复），绝不永久删除。
    // 不再通过 AppleScript 调用 Finder：那会额外触发「自动化 / 控制访达」TCC 授权，
    // 也是用户反复看到权限弹窗的来源之一。
    const QFileInfo fi(path);
    if (!fi.exists()) return Error::io(QStringLiteral("文件不存在：%1").arg(path));

    QString pathInTrash;
    if (!QFile::moveToTrash(fi.absoluteFilePath(), &pathInTrash)) {
        return Error::io(QStringLiteral("移入废纸篓失败：%1").arg(path));
    }
    return Error::ok();
}

Error MacPlatformAdapter::prepareHotUpdate(const QString &packagePath) const
{
    // 热更新：解压 zip 到 staging，校验 Pixora.app，生成「等进程退出 → 替换 → 重启」脚本。
    // 只在应用以 .app bundle 形式运行时可用；开发目录运行时提示走手动安装。
    const QString bundle = runningAppBundlePath();
    if (bundle.isEmpty())
        return Error::io(QStringLiteral("当前不是以 .app 应用包运行，热更新不可用，请用 DMG 手动安装"));

    const QString stagingRoot = hotUpdateRoot();
    QString stagedApp;
    const Error error = buildUpdateScript(stagingRoot, packagePath, bundle, &stagedApp);
    if (error) return error;
    return Error::ok();
}

Error MacPlatformAdapter::buildUpdateScript(const QString &stagingRoot, const QString &packagePath,
                                            const QString &targetBundlePath, QString *stagedAppOut)
{
    const QFileInfo fi(packagePath);
    if (!fi.exists()) return Error::io(QStringLiteral("更新包不存在：%1").arg(packagePath));
    if (fi.suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) != 0)
        return Error::io(QStringLiteral("热更新需要 zip 更新包：%1").arg(packagePath));
    // 目标可以是 bundle 根（.../Pixora.app）或可执行文件路径（.../Pixora.app/Contents/MacOS/Pixora）
    QString targetBundle = targetBundlePath;
    const int exeMarker = targetBundle.lastIndexOf(QStringLiteral(".app/Contents/MacOS/"));
    if (exeMarker > 0) {
        targetBundle = targetBundle.left(exeMarker + QStringLiteral(".app").size());
    } else if (!targetBundle.endsWith(QStringLiteral(".app"))) {
        return Error::io(QStringLiteral("目标不是 .app 应用包：%1").arg(targetBundlePath));
    }

    // staging 每次清空重建，避免残留旧版本文件
    QDir(stagingRoot).removeRecursively();
    const QString staging = QDir(stagingRoot).filePath(QStringLiteral("staging"));
    if (!QDir().mkpath(staging))
        return Error::io(QStringLiteral("无法创建更新目录：%1").arg(staging));

    // ditto 保留 .app 的权限、符号链接与扩展属性（unzip 会破坏 bundle 结构）
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/ditto"),
               { QStringLiteral("-x"), QStringLiteral("-k"),
                 fi.absoluteFilePath(), staging });
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(120000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return Error::io(QStringLiteral("解压更新包失败：%1")
                             .arg(QString::fromUtf8(proc.readAllStandardError().left(200))));
    }

    // 定位解压出的 Pixora.app（zip 根目录直接是它，或嵌套一层）
    QString stagedApp;
    const QDir stagingDir(staging);
    const QStringList candidates = stagingDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : candidates) {
        const QString candidate = stagingDir.filePath(name);
        if (name.endsWith(QStringLiteral(".app")) &&
            QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("Contents/MacOS/Pixora")))) {
            stagedApp = candidate;
            break;
        }
    }
    if (stagedApp.isEmpty()) {
        // 兜底：staging 根目录本身是 bundle 内容
        if (QFileInfo::exists(QDir(staging).filePath(QStringLiteral("Contents/MacOS/Pixora")))) {
            stagedApp = staging;
        } else {
            return Error::io(QStringLiteral("更新包内未找到 Pixora.app，包可能已损坏"));
        }
    }

    // 生成替换脚本：等待当前进程退出 → 删除旧包 → 拷贝新包 → ad-hoc 重签 → 重启
    const QString scriptPath = QDir(stagingRoot).filePath(QStringLiteral("apply-update.sh"));
    const QString logPath = QDir(stagingRoot).filePath(QStringLiteral("apply-update.log"));
    QString script;
    script += QStringLiteral("#!/bin/bash\n");
    script += QStringLiteral("TARGET=%1\n").arg(quoteShell(targetBundle));
    script += QStringLiteral("STAGED=%1\n").arg(quoteShell(stagedApp));
    script += QStringLiteral("LOG=%1\n").arg(quoteShell(logPath));
    script += QStringLiteral("exec >> \"$LOG\" 2>&1\n");
    script += QStringLiteral("echo \"[$(date)] apply update start\"\n");
    // 最多等待 60 秒让当前进程退出
    script += QStringLiteral("for i in $(seq 1 120); do\n");
    script += QStringLiteral("  pgrep -f \"$TARGET/Contents/MacOS/Pixora\" >/dev/null 2>&1 || break\n");
    script += QStringLiteral("  sleep 0.5\n");
    script += QStringLiteral("done\n");
    script += QStringLiteral("sleep 1\n");
    script += QStringLiteral("rm -rf \"$TARGET\"\n");
    script += QStringLiteral("if cp -R \"$STAGED\" \"$TARGET\"; then\n");
    script += QStringLiteral("  echo \"copied new bundle\"\n");
    // ad-hoc 重签（CI 与本地打包流程一致），失败不阻断启动
    script += QStringLiteral("  /usr/bin/codesign --force --deep --sign - \"$TARGET\" 2>/dev/null || true\n");
    // 清除隔离属性，避免替换后 Gatekeeper 再次拦截
    script += QStringLiteral("  /usr/bin/xattr -cr \"$TARGET\" 2>/dev/null || true\n");
    // 让 LaunchServices 重新登记 bundle：否则 Finder / Dock 会继续显示上一版的图标缓存
    script += QStringLiteral("  /usr/bin/touch \"$TARGET\" 2>/dev/null || true\n");
    script += QStringLiteral("  /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f \"$TARGET\" 2>/dev/null || true\n");
    script += QStringLiteral("  /usr/bin/open \"$TARGET\"\n");
    script += QStringLiteral("else\n");
    script += QStringLiteral("  echo \"copy failed\"\n");
    script += QStringLiteral("fi\n");
    script += QStringLiteral("rm -f %1\n").arg(quoteShell(scriptPath));

    QFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error::io(QStringLiteral("无法写入更新脚本：%1").arg(scriptPath));
    scriptFile.write(script.toUtf8());
    scriptFile.close();
    QFile::setPermissions(scriptPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    if (stagedAppOut) *stagedAppOut = stagedApp;
    return Error::ok();
}

Error MacPlatformAdapter::restartToUpdate() const
{
    const QString scriptPath = QDir(hotUpdateRoot()).filePath(QStringLiteral("apply-update.sh"));
    if (!QFileInfo::exists(scriptPath))
        return Error::io(QStringLiteral("更新尚未就绪"));
    if (!QProcess::startDetached(QStringLiteral("/bin/bash"), { scriptPath }))
        return Error::io(QStringLiteral("无法启动更新脚本"));
    return Error::ok();
}

bool MacPlatformAdapter::hotUpdateSupported() const
{
    // .app bundle 运行且所在目录可写（如 /Applications 或用户目录）即可热更新
    const QString bundle = runningAppBundlePath();
    if (bundle.isEmpty()) return false;
    return QFileInfo(QFileInfo(bundle).absolutePath()).isWritable();
}

void MacPlatformAdapter::revealInFileManager(const QString &path) const
{
    if (path.isEmpty()) return;
    // 使用 LaunchServices 的 open -R 在访达中定位文件，避免 AppleScript 触发的
    // 「Pixora 想要控制访达」自动化授权弹窗。
    if (QProcess::startDetached(QStringLiteral("/usr/bin/open"),
                                { QStringLiteral("-R"), QFileInfo(path).absoluteFilePath() })) {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

QString MacPlatformAdapter::folderPickerTitle() const { return QStringLiteral("选择照片文件夹"); }
QString MacPlatformAdapter::keyModifierName() const { return QStringLiteral("⌘"); }

} // namespace pixora
