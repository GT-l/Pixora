#include "UpdateChecker.h"
#include "PlatformAdapter.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QVersionNumber>

namespace pixora {
namespace {
constexpr auto kReleasesApi =
    "https://api.github.com/repos/GT-l/Pixora/releases/latest";
constexpr auto kReleasesPage =
    "https://github.com/GT-l/Pixora/releases/latest";
constexpr auto kCurrentVersion = PIXORA_VERSION_STRING;
} // namespace

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent)
{
    setStatus(QStringLiteral("尚未检查更新"));
}

bool UpdateChecker::busy() const { return m_busy; }
QString UpdateChecker::status() const { return m_status; }
bool UpdateChecker::updateAvailable() const { return m_updateAvailable; }
QString UpdateChecker::latestVersion() const { return m_latestVersion; }
QString UpdateChecker::releaseNotes() const { return m_releaseNotes; }
qint64 UpdateChecker::downloadedBytes() const { return m_downloaded; }
qint64 UpdateChecker::totalBytes() const { return m_total; }

void UpdateChecker::setBusy(bool value)
{
    if (m_busy == value) return;
    m_busy = value;
    emit busyChanged();
}

void UpdateChecker::setStatus(const QString &value)
{
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

bool UpdateChecker::isNewer(const QString &remote, const QString &local)
{
    const QVersionNumber r = QVersionNumber::fromString(remote);
    const QVersionNumber l = QVersionNumber::fromString(local);
    if (r.isNull() || l.isNull()) return false;
    return QVersionNumber::compare(r, l) > 0;
}

QString UpdateChecker::platformAssetName() const
{
#ifdef Q_OS_MACOS
    return QStringLiteral("macOS-arm64.dmg");
#else
    return QStringLiteral("Windows-x64.zip");
#endif
}

QString UpdateChecker::downloadDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) dir = QDir::tempPath();
    const QString target = QDir(dir).filePath(QStringLiteral("PixoraUpdates"));
    QDir().mkpath(target);
    return target;
}

void UpdateChecker::check()
{
    if (m_busy) return;
    setBusy(true);
    setStatus(QStringLiteral("正在检查更新…"));

    QNetworkRequest request(QUrl(QStringLiteral(kReleasesApi)));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_checkReply = m_manager.get(request);
    connect(m_checkReply, &QNetworkReply::finished, this, &UpdateChecker::onCheckFinished);
}

void UpdateChecker::onCheckFinished()
{
    setBusy(false);
    QNetworkReply *reply = m_checkReply;
    m_checkReply = nullptr;
    if (!reply) return;
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError error = reply->error();
    reply->deleteLater();

    if (error != QNetworkReply::NoError) {
        setStatus(QStringLiteral("检查更新失败：%1").arg(reply->errorString()));
        emit errorOccurred(status());
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setStatus(QStringLiteral("更新信息解析失败"));
        emit errorOccurred(status());
        return;
    }

    const QJsonObject obj = doc.object();
    const QString tag = obj.value(QStringLiteral("tag_name")).toString();
    const QString version = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
    if (version.isEmpty()) {
        setStatus(QStringLiteral("更新信息缺少版本号"));
        emit errorOccurred(status());
        return;
    }

    m_latestVersion = version;
    m_releaseNotes = obj.value(QStringLiteral("body")).toString();
    m_updateAvailable = isNewer(version, QStringLiteral(kCurrentVersion));
    emit updateAvailableChanged();

    const QString assetSuffix = platformAssetName();
    const QJsonArray assets = obj.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &v : assets) {
        const QJsonObject asset = v.toObject();
        const QString name = asset.value(QStringLiteral("name")).toString();
        if (name.endsWith(assetSuffix, Qt::CaseInsensitive)) {
            m_downloadUrl = asset.value(QStringLiteral("browser_download_url")).toString();
            break;
        }
    }

    if (m_updateAvailable) {
        setStatus(m_downloadUrl.isEmpty()
                      ? QStringLiteral("发现新版本 %1，但当前平台安装包暂不可用").arg(version)
                      : QStringLiteral("发现新版本 %1，可下载安装").arg(version));
    } else {
        setStatus(QStringLiteral("已是最新版本（%1）").arg(QStringLiteral(kCurrentVersion)));
    }
}

void UpdateChecker::downloadAndInstall()
{
    if (m_busy || m_downloadUrl.isEmpty()) {
        if (m_downloadUrl.isEmpty()) {
            setStatus(QStringLiteral("当前平台安装包不可用，请到发布页手动下载"));
            emit errorOccurred(status());
        }
        return;
    }
    setBusy(true);
    m_downloaded = 0;
    m_total = 0;
    emit downloadProgressChanged();
    setStatus(QStringLiteral("正在下载更新…"));

    const QString fileName = QUrl(m_downloadUrl).fileName();
    m_downloadPath = QDir(downloadDir()).filePath(fileName);
    if (QFile::exists(m_downloadPath)) QFile::remove(m_downloadPath);

    QNetworkRequest request(QUrl(m_downloadUrl));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_downloadReply = m_manager.get(request);
    connect(m_downloadReply, &QNetworkReply::downloadProgress,
            this, &UpdateChecker::onDownloadProgress);
    connect(m_downloadReply, &QNetworkReply::finished,
            this, &UpdateChecker::onDownloadFinished);
}

void UpdateChecker::onDownloadProgress(qint64 received, qint64 total)
{
    m_downloaded = received;
    m_total = total;
    emit downloadProgressChanged();
}

void UpdateChecker::onDownloadFinished()
{
    setBusy(false);
    QNetworkReply *reply = m_downloadReply;
    m_downloadReply = nullptr;
    if (!reply) return;
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError error = reply->error();
    reply->deleteLater();

    if (error != QNetworkReply::NoError) {
        setStatus(QStringLiteral("下载失败：%1").arg(reply->errorString()));
        emit errorOccurred(status());
        return;
    }

    QSaveFile file(m_downloadPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit()) {
        setStatus(QStringLiteral("保存更新包失败：%1").arg(file.errorString()));
        emit errorOccurred(status());
        return;
    }

    setStatus(QStringLiteral("更新包已下载，正在安装…"));
    const Error installError = PlatformAdapter::instance().installUpdate(m_downloadPath);
    if (installError) {
        setStatus(installError.message());
        emit errorOccurred(status());
        return;
    }
    setStatus(QStringLiteral("更新已就绪，请按提示完成安装"));
    emit installed();
}

void UpdateChecker::openReleasePage() const
{
    QDesktopServices::openUrl(QUrl(QStringLiteral(kReleasesPage)));
}

} // namespace pixora
