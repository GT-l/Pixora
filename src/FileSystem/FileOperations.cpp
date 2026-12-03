#include "FileOperations.h"
#include "PlatformAdapter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace pixora {

FileOperations::FileOperations(QObject *parent) : QObject(parent) {}

QString FileOperations::uniquePath(const QString &target)
{
    const QFileInfo fi(target);
    if (!fi.exists()) return target;
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : QStringLiteral(".%1").arg(fi.suffix());
    for (int i = 1; i < 10000; ++i) {
        const QString candidate = QDir(dir).filePath(QStringLiteral("%1 (%2)%3").arg(base).arg(i).arg(suffix));
        if (!QFile::exists(candidate)) return candidate;
    }
    return target;
}

QStringList FileOperations::conflicts(const QStringList &sources, const QString &targetDir)
{
    QStringList result;
    for (const QString &src : sources) {
        const QString target = QDir(targetDir).filePath(QFileInfo(src).fileName());
        if (QFile::exists(target)) result << target;
    }
    return result;
}

FileOpResult FileOperations::copy(const QString &source, const QString &targetPath, ConflictPolicy policy) const
{
    FileOpResult r;
    r.source = source;
    const QFileInfo srcInfo(source);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        r.error = QStringLiteral("源文件不存在：%1").arg(source);
        return r;
    }

    QString target = targetPath;
    if (QFile::exists(target)) {
        if (policy == ConflictPolicy::Skip) {
            r.ok = true;
            r.target = target;
            r.error = QStringLiteral("skipped:exists");
            return r;
        }
        if (policy == ConflictPolicy::AutoRename) {
            target = uniquePath(target);
        }
        // Overwrite：调用方必须已经二次确认
    }

    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFile::exists(target) && !QFile::remove(target)) {
        r.error = QStringLiteral("无法覆盖目标文件：%1").arg(target);
        return r;
    }
    if (!QFile::copy(source, target)) {
        r.error = QStringLiteral("复制失败：%1 → %2").arg(source, target);
        return r;
    }
    r.ok = true;
    r.target = target;
    return r;
}

FileOpResult FileOperations::move(const QString &source, const QString &targetPath, ConflictPolicy policy) const
{
    FileOpResult r;
    r.source = source;
    const QFileInfo srcInfo(source);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        r.error = QStringLiteral("源文件不存在：%1").arg(source);
        return r;
    }

    QString target = targetPath;
    if (QFile::exists(target)) {
        if (policy == ConflictPolicy::Skip) {
            r.ok = true;
            r.target = target;
            r.error = QStringLiteral("skipped:exists");
            return r;
        }
        if (policy == ConflictPolicy::AutoRename)
            target = uniquePath(target);
    }

    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFile::exists(target) && !QFile::remove(target)) {
        r.error = QStringLiteral("无法覆盖目标文件：%1").arg(target);
        return r;
    }
    if (!QFile::rename(source, target)) {
        // 跨盘符时 rename 可能失败：退化为复制 + 删除
        if (QFile::copy(source, target) && QFile::remove(source)) {
            r.ok = true;
            r.target = target;
            return r;
        }
        r.error = QStringLiteral("移动失败：%1 → %2").arg(source, target);
        return r;
    }
    r.ok = true;
    r.target = target;
    return r;
}

FileOpResult FileOperations::rename(const QString &source, const QString &newName) const
{
    FileOpResult r;
    r.source = source;
    const QFileInfo fi(source);
    if (!fi.exists()) {
        r.error = QStringLiteral("文件不存在：%1").arg(source);
        return r;
    }
    const QString target = QDir(fi.absolutePath()).filePath(newName);
    if (QFile::exists(target)) {
        r.error = QStringLiteral("目标文件已存在，禁止静默覆盖：%1").arg(target);
        return r;
    }
    if (!QFile::rename(source, target)) {
        r.error = QStringLiteral("重命名失败：%1 → %2").arg(source, target);
        return r;
    }
    r.ok = true;
    r.target = target;
    return r;
}

FileOpResult FileOperations::trash(const QString &path) const
{
    FileOpResult r;
    r.source = path;
    if (!QFile::exists(path)) {
        r.error = QStringLiteral("文件不存在：%1").arg(path);
        return r;
    }
    const Error err = PlatformAdapter::instance().moveToTrash(path);
    if (err) {
        r.error = err.message();
        return r;
    }
    r.ok = true;
    return r;
}

} // namespace pixora
