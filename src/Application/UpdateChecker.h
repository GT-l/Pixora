#pragma once

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>

namespace pixora {

// 自动更新：读取公开的 GitHub Releases，比较版本，下载当前平台更新包并热更新。
//
// 热更新流程：
//   1. check()            读取 releases/latest，选择平台 zip 资产
//   2. downloadAndInstall() 下载 zip → 解压到 staging → 生成替换脚本
//   3. restartToUpdate()  启动脚本（detached）→ 应用退出 → 脚本替换 → 自动重启
//
// 降级策略：平台 zip 资产缺失时回退 DMG / 发布页手动安装。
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
    // 更新包已下载并完成 staging 校验，只差重启应用完成替换
    Q_PROPERTY(bool hotUpdateReady READ hotUpdateReady NOTIFY hotUpdateReadyChanged)
    // 当前运行环境是否支持热更新（开发目录运行 / 目录不可写时为 false）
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

    // 版本比较：返回 true 表示 remote 比 local 新
    static bool isNewer(const QString &remote, const QString &local);

    // tag/版本名规范化：去掉 v 前缀、预发布后缀（"1.5.0-rc.1"）与构建号（"1.5.0+2"），
    // 只留纯数字版本段，供 isNewer 统一比较（C4：避免解析边界导致"永远已最新"）
    static QString normalizeTagVersion(const QString &tag);

    // 从 Release 资产名列表中选择当前平台的更新包。
    // 规则：优先 zip（热更新包），其次平台安装包（DMG），不认识的返回空。
    // macOS 期望名形如 Pixora-1.2.0-macOS-arm64.zip/.dmg
    // Windows 期望名形如 Pixora-1.2.0-Windows-x64.zip
    static QString selectUpdateAsset(const QStringList &assetNames);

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
    void onDownloadProgress(qint64 received, qint64 total);
    void onDownloadFinished();

private:
    void setBusy(bool value);
    void setStatus(const QString &value);
    void setHotUpdateReady(bool value);
    QString downloadDir() const;

    QNetworkAccessManager m_manager;
    QNetworkReply *m_checkReply = nullptr;
    QNetworkReply *m_atomReply = nullptr;
    bool m_triedAtom = false;
    QNetworkReply *m_downloadReply = nullptr;
    QString m_downloadUrl;
    QString m_downloadPath;
    QString m_status;
    QString m_latestVersion;
    QString m_releaseNotes;
    bool m_busy = false;
    bool m_updateAvailable = false;
    bool m_hotUpdateReady = false;
    qint64 m_downloaded = 0;
    qint64 m_total = 0;
};

} // namespace pixora
