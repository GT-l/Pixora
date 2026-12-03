#include "MacPlatformAdapter.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace pixora {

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

Error MacPlatformAdapter::installUpdate(const QString &packagePath) const
{
    // macOS：打开已下载的 .dmg，由用户将新版 Pixora 拖入「应用程序」完成安装。
    // 不做静默替换正在运行的应用包，避免破坏沙盒签名与运行中的应用。
    const QFileInfo fi(packagePath);
    if (!fi.exists()) return Error::io(QStringLiteral("更新包不存在：%1").arg(packagePath));
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath())))
        return Error::io(QStringLiteral("无法打开更新包：%1").arg(packagePath));
    return Error::ok();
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
