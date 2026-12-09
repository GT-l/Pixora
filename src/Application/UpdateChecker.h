#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace pixora {

// 自动更新：读取公开的 GitHub Releases，比较版本，下载当前平台更新包并热更新。
//
// 热更新流程：
//   1. check()            读取 releases/latest，选择平台 zip 资产
//   2. downloadAndInstall() 流式下载 zip → 解压到 staging → 生成替换脚本
//   3. restartToUpdate()  启动脚本（detached）→ 应用退出 → 脚本替换 → 自动重启
//
// 下载健壮性（v1.6）：UserAgent + 重定向 + 20s 无数据超时 + 3 次重试 +
// Range 断点续传 + 镜像兜底 + zip 魔数校验。整包不再 readAll 进内存。
class UpdateChecker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateAvailableChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateAvailableChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY updateAvailableChanged)
    Q_PROPERTY(qint64 downloadedBytes READ downloadedBytes NOTIFY downloadProgressChanged)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY downloadProgressChanged)
    Q_PROPERTY(bool hotUpdateReady READ hotUpdateReady NOTIFY hotUpdateReadyChanged)
    Q_PROPERTY(bool hotUpdateSupported READ hotUpdateSupported CONSTANT)

public:
    explicit UpdateChecker(QObject *parent = nullptr);

    bool busy() const;
    QString status() const;
    bool updateAvailable() const;
    QString latestVersion() const;
    QString releaseNotes() const;
    qint64 downloadedBytes() const;
    qint64 totalBytes() const;
    bool hotUpdateReady() const;
    bool hotUpdateSupported() const;

    Q_INVOKABLE void check();
    Q_INVOKABLE void downloadAndInstall();
    Q_INVOKABLE void restartToUpdate();
    Q_INVOKABLE void openReleasePage() const;

    static bool isNewer(const QString &remote, const QString &local);
    static QString normalizeTagVersion(const QString &tag);
    static QString selectUpdateAsset(const QStringList &assetNames);

    // v1.6 可测试辅助
    static QString applyMirror(const QString &url, const QString &mirrorBase);
    static bool looksLikeZip(const QByteArray &head);
    static QStringList defaultMirrors();

signals:
    void busyChanged();
    void statusChanged();
    void updateAvailableChanged();
    void downloadProgressChanged();
    void hotUpdateReadyChanged();
    void errorOccurred(const QString &message);
    void installed();

private slots:
    void onAtomFinished();
    void tryAtomFeed();
    void onCheckFinished();
    void onDownloadReadyRead();
    void onDownloadProgress(qint64 received, qint64 total);
    void onDownloadFinished();
    void startDownload(qint64 offset);

private:
    void setBusy(bool value);
    void setStatus(const QString &value);
    void setHotUpdateReady(bool value);
    QString downloadDir() const;
    void abortDownload();

    QNetworkAccessManager m_manager;
    QNetworkReply *m_checkReply = nullptr;
    QNetworkReply *m_atomReply = nullptr;
    bool m_triedAtom = false;
    QNetworkReply *m_downloadReply = nullptr;
    QFile m_partFile;
    QTimer m_stallTimer;
    QString m_downloadUrl;
    QString m_downloadPath;
    QString m_status;
    QString m_latestVersion;
    QString m_releaseNotes;
    bool m_busy = false;
    bool m_updateAvailable = false;
    bool m_hotUpdateReady = false;
    bool m_expectingRange = false;
    int m_retryCount = 0;
    qint64 m_downloadBase = 0;
    QStringList m_mirrors;
    qint64 m_downloaded = 0;
    qint64 m_total = 0;
};

} // namespace pixora
