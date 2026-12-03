#pragma once

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>

namespace pixora {

// 自动更新：读取公开的 GitHub Releases，比较版本，下载当前平台资产并安装。
// 只在用户主动点击「检查更新 / 立即更新」时联网，不后台偷偷联网。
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

public:
    explicit UpdateChecker(QObject *parent = nullptr);

    bool busy() const;
    QString status() const;
    bool updateAvailable() const;
    QString latestVersion() const;
    QString releaseNotes() const;
    qint64 downloadedBytes() const;
    qint64 totalBytes() const;

    Q_INVOKABLE void check();
    Q_INVOKABLE void downloadAndInstall();
    Q_INVOKABLE void openReleasePage() const;

    // 版本比较：返回 true 表示 remote 比 local 新
    static bool isNewer(const QString &remote, const QString &local);

signals:
    void busyChanged();
    void statusChanged();
    void updateAvailableChanged();
    void downloadProgressChanged();
    void errorOccurred(const QString &message);
    void installed();

private slots:
    void onCheckFinished();
    void onDownloadProgress(qint64 received, qint64 total);
    void onDownloadFinished();

private:
    void setBusy(bool value);
    void setStatus(const QString &value);
    QString platformAssetName() const;
    QString downloadDir() const;

    QNetworkAccessManager m_manager;
    QNetworkReply *m_checkReply = nullptr;
    QNetworkReply *m_downloadReply = nullptr;
    QString m_downloadUrl;
    QString m_downloadPath;
    QString m_status;
    QString m_latestVersion;
    QString m_releaseNotes;
    bool m_busy = false;
    bool m_updateAvailable = false;
    qint64 m_downloaded = 0;
    qint64 m_total = 0;
};

} // namespace pixora
