#include "FileOperations.h"
#include "PlatformAdapter.h"
#include "XmpMetadata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace pixora {

FileOperations::FileOperations(QObject *parent) : QObject(parent) {}

static QString unusedPath(const QString &target, bool withSidecar)
{
    const QFileInfo fi(target);
    auto available = [withSidecar](const QString &path) {
        return !QFile::exists(path) && (!withSidecar || !QFile::exists(XmpMetadata::sidecarPath(path)));
    };
    if (available(target)) return target;
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : QStringLiteral(".%1").arg(fi.suffix());
    for (int i = 1; i < 10000; ++i) {
        const QString candidate = QDir(dir).filePath(QStringLiteral("%1 (%2)%3").arg(base).arg(i).arg(suffix));
        if (available(candidate)) return candidate;
    }
    return {};
}

QString FileOperations::uniquePath(const QString &target)
{
    return unusedPath(target, false);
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

static FileOpResult transfer(const QString &source, QString target, ConflictPolicy policy, bool move)
{
    FileOpResult r;
    r.source = source;
    const QFileInfo src(source);
    if (!src.isFile()) {
        r.error = QStringLiteral("源文件不存在：%1").arg(source);
        return r;
    }
    const QFileInfo dest(target);
    if (dest.exists() && policy == ConflictPolicy::Skip) {
        r.ok = true;
        r.target = target;
        r.error = QStringLiteral("skipped:exists");
        return r;
    }
    if (dest.exists() && policy == ConflictPolicy::AutoRename)
        target = FileOperations::uniquePath(target);
    if (target.isEmpty() || !QDir().mkpath(dest.absolutePath())) {
        r.error = QStringLiteral("无法创建目标路径：%1").arg(target);
        return r;
    }
    if (policy == ConflictPolicy::Overwrite && dest.exists()) {
        if (src == dest || src.canonicalFilePath() == dest.canonicalFilePath() || dest.isSymLink() || !dest.isFile()) {
            r.error = QStringLiteral("禁止覆盖原文件、链接或目录：%1").arg(target);
            return r;
        }
        // 先完整写入同目录临时文件，提交成功后才允许移除源文件。
        QFile input(source);
        QSaveFile output(target);
        if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
            r.error = QStringLiteral("无法打开源文件或目标文件：%1").arg(target);
            return r;
        }
        QByteArray buffer(1024 * 1024, Qt::Uninitialized);
        qint64 bytes;
        while ((bytes = input.read(buffer.data(), buffer.size())) > 0) {
            if (output.write(buffer.constData(), bytes) != bytes) {
                r.error = output.errorString();
                return r;
            }
        }
        if (bytes < 0 || output.pos() != src.size() || !output.commit()) {
            r.error = QStringLiteral("覆盖失败：%1").arg(target);
            return r;
        }
        input.close();
        if (move && !QFile::remove(source)) {
            r.error = QStringLiteral("已复制，无法移除源文件：%1").arg(source);
            return r;
        }
    } else if (!(move ? QFile::rename(source, target) : QFile::copy(source, target))) {
        r.error = QStringLiteral("文件操作失败：%1 → %2").arg(source, target);
        return r;
    }
    r.ok = true;
    r.target = target;
    return r;
}

static FileOpResult transferPhoto(const QString &source, QString target, ConflictPolicy policy, bool move)
{
    const QString side = XmpMetadata::sidecarPath(source);
    if (XmpMetadata::writesEmbedded(source) || !QFile::exists(side) || QFileInfo(source) == QFileInfo(side))
        return transfer(source, target, policy, move);

    // RAW / TIFF 的星级由同名 XMP 保存。重命名时一同避开两种冲突。
    if (policy == ConflictPolicy::AutoRename)
        target = unusedPath(target, true);
    if (policy == ConflictPolicy::Skip && QFile::exists(XmpMetadata::sidecarPath(target))) {
        FileOpResult skipped;
        skipped.ok = true;
        skipped.source = source;
        skipped.target = target;
        skipped.error = QStringLiteral("skipped:exists");
        return skipped;
    }
    // 可能与其他原片共用 sidecar，移动后仍保留原目录的 XMP。
    auto r = transfer(source, target, policy, false);
    if (!r.ok || !r.error.isEmpty()) return r;
    const auto metadata = transfer(side, XmpMetadata::sidecarPath(r.target),
                                   policy == ConflictPolicy::Overwrite ? policy : ConflictPolicy::Skip, false);
    if (!metadata.ok || !metadata.error.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("照片已复制，XMP 未复制：%1").arg(metadata.error);
    } else if (move && !QFile::remove(source)) {
        r.ok = false;
        r.error = QStringLiteral("已复制，无法移除源文件：%1").arg(source);
    }
    return r;
}

FileOpResult FileOperations::copy(const QString &source, const QString &targetPath, ConflictPolicy policy) const
{
    return transferPhoto(source, targetPath, policy, false);
}

FileOpResult FileOperations::move(const QString &source, const QString &targetPath, ConflictPolicy policy) const
{
    return transferPhoto(source, targetPath, policy, true);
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
