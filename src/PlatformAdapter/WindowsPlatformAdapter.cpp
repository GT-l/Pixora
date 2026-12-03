#include "WindowsPlatformAdapter.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace pixora {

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

Error WindowsPlatformAdapter::installUpdate(const QString &packagePath) const
{
    // Windows：更新包是 zip。解压到应用旁的「更新」目录并用资源管理器打开，
    // 用户关闭当前 Pixora 后把新文件复制到应用目录即可完成更新。
    // 不静默覆盖正在运行的 exe（Windows 会锁定运行中的可执行文件）。
    const QFileInfo fi(packagePath);
    if (!fi.exists()) return Error::io(QStringLiteral("更新包不存在：%1").arg(packagePath));
    const QString targetDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("PixoraUpdate"));
    QDir().mkpath(targetDir);
    const QString script = QStringLiteral(
        "Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force; "
        "Start-Process explorer.exe '%2'")
        .arg(QDir::toNativeSeparators(fi.absoluteFilePath()),
             QDir::toNativeSeparators(targetDir));
    QProcess::startDetached(QStringLiteral("powershell.exe"),
                            { QStringLiteral("-NoProfile"), QStringLiteral("-Command"), script });
    return Error::ok();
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
