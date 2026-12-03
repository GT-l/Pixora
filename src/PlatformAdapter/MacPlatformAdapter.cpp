#include "MacPlatformAdapter.h"

#include <QDesktopServices>
#include <QDir>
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
    // 使用 Finder AppleScript 将文件移入系统废纸篓（可恢复），绝不永久删除。
    const QFileInfo fi(path);
    if (!fi.exists()) return Error::io(QStringLiteral("文件不存在：%1").arg(path));

    const QString script = QStringLiteral(
        "tell application \"Finder\" to delete POSIX file \"%1\"").arg(path);
    QProcess proc;
    proc.start(QStringLiteral("osascript"), { QStringLiteral("-e"), script });
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
        return Error::io(QStringLiteral("移入废纸篓失败：%1").arg(
            QString::fromUtf8(proc.readAllStandardError()).trimmed()));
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
    const QString script = QStringLiteral(
        "tell application \"Finder\" to reveal POSIX file \"%1\"\ntell application \"Finder\" to activate")
        .arg(path);
    QProcess::execute(QStringLiteral("osascript"), { QStringLiteral("-e"), script });
}

QString MacPlatformAdapter::folderPickerTitle() const { return QStringLiteral("选择照片文件夹"); }
QString MacPlatformAdapter::keyModifierName() const { return QStringLiteral("⌘"); }

} // namespace pixora
