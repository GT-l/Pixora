#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QDir>
#include <QFutureWatcher>
#include <QObject>
#include <QSet>
#include <QStringList>

namespace pixora {

// 文件夹扫描：完全异步（QtConcurrent），大目录不阻塞 UI。
// 扫描仅枚举文件与读取属性，不解码图片；图片尺寸由 ImageEngine 延后读取。
class FileScanner : public QObject
{
    Q_OBJECT
public:
    explicit FileScanner(QObject *parent = nullptr);
    ~FileScanner() override;

    // 支持的静态图片与 RAW 格式后缀（小写）
    static QStringList supportedExtensions();
    static QString extensionFormat(const QString &suffix);

    void scan(const QString &folderPath, bool recursive = false);
    void cancel();
    bool isRunning() const;

    // 计算稳定文件身份：路径规范化（去除 ./..、统一大小写与分隔符）+ 大小 + 修改时间
    static QString fileIdentity(const QString &absolutePath);

    // macOS TCC 保护目录（桌面 / 文稿 / 下载 / iCloud Drive 及其子目录）。
    // 在用户通过系统选择器亲自授权前，不要主动枚举这些目录，否则会触发权限弹窗。
    static bool isTccProtectedFolder(const QString &path);

signals:
    void progress(int scanned, int total);
    void finished(const QVector<PhotoRecord> &photos, const pixora::Error &error);
    void cancelled();

private:
    QVector<PhotoRecord> doScan(const QString &folderPath, bool recursive) const;
    void collect(const QDir &dir, bool recursive, QVector<PhotoRecord> &out, QSet<QString> &seen) const;

    QFutureWatcher<QVector<PhotoRecord>> *m_watcher = nullptr;
    QString m_currentPath;
};

} // namespace pixora
