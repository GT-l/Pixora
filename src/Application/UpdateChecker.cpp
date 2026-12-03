#include "UpdateChecker.h"
#include "PlatformAdapter.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QTimer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QVersionNumber>

namespace pixora {
namespace {
const QString kReleasesApi = QStringLiteral("https://api.github.com/repos/GT-l/Pixora/releases/latest");
const QString kReleasesPage = QStringLiteral("https://github.com/GT-l/Pixora/releases/latest");
const QString kCurrentVersion = QStringLiteral(PIXORA_VERSION_STRING);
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

QString UpdateChecker::selectUpdateAsset(const QStringList &assetNames)
{
    // 优先 zip（热更新包），其次 DMG（macOS 手动安装兜底）。
    // 通过平台标记精确匹配，避免误选其他平台的资产。
#ifdef Q_OS_MACOS
    const QString platformTag = QStringLiteral("macOS-arm64");
#else
    const QString platformTag = QStringLiteral("Windows-x64");
#endif
    QString zipAsset;
    QString installerAsset;
    for (const QString &name : assetNames) {
        if (!name.contains(platformTag, Qt::CaseInsensitive)) continue;
        if (name.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive) && zipAsset.isEmpty())
            zipAsset = name;
        // macOS 的热更新兜底是 DMG；Windows 的安装器（Setup.exe）不走热更新
#ifdef Q_OS_MACOS
        if (name.endsWith(QStringLiteral(".dmg"), Qt::CaseInsensitive) && installerAsset.isEmpty())
            installerAsset = name;
#endif
    }
    return zipAsset.isEmpty() ? installerAsset : zipAsset;
}

bool UpdateChecker::hotUpdateReady() const { return m_hotUpdateReady; }

bool UpdateChecker::hotUpdateSupported() const
{
    return PlatformAdapter::instance().hotUpdateSupported();
}

void UpdateChecker::setHotUpdateReady(bool value)
{
    if (m_hotUpdateReady == value) return;
    m_hotUpdateReady = value;
    emit hotUpdateReadyChanged();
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

    QNetworkRequest request{QUrl{kReleasesApi}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_checkReply = m_manager.get(request);
    connect(m_checkReply, &QNetworkReply::finished, this, &UpdateChecker::onCheckFinished);

    // 超时保护：网络被拦截时请求会长时间挂起，busy 一直为 true 会让按钮「点了没反应」
    QTimer::singleShot(15000, this, [this]() {
        if (m_checkReply) m_checkReply->abort();
    });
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
        // 403 多为 GitHub API 限流（同一 IP 每小时 60 次）
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (httpStatus == 403)
            setStatus(QStringLiteral("检查更新失败：GitHub API 访问受限（稍后重试）"));
        else if (error == QNetworkReply::OperationCanceledError)
            setStatus(QStringLiteral("检查更新超时：请检查网络或系统代理设置"));
        else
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
    m_updateAvailable = isNewer(version, kCurrentVersion);
    emit updateAvailableChanged();

    QStringList assetNames;
    const QJsonArray assets = obj.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &v : assets)
        assetNames << v.toObject().value(QStringLiteral("name")).toString();
    const QString selected = selectUpdateAsset(assetNames);
    m_downloadUrl.clear();
    for (const QJsonValue &v : assets) {
        const QJsonObject asset = v.toObject();
        if (asset.value(QStringLiteral("name")).toString() == selected) {
            m_downloadUrl = asset.value(QStringLiteral("browser_download_url")).toString();
            break;
        }
    }

    if (m_updateAvailable) {
        setStatus(m_downloadUrl.isEmpty()
                      ? QStringLiteral("发现新版本 %1，但当前平台更新包暂不可用").arg(version)
                      : QStringLiteral("发现新版本 %1，可下载并自动更新").arg(version));
    } else {
        setStatus(QStringLiteral("已是最新版本（%1）").arg(kCurrentVersion));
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
    setHotUpdateReady(false);
    emit downloadProgressChanged();
    setStatus(QStringLiteral("正在下载更新…"));

    const QString fileName = QUrl(m_downloadUrl).fileName();
    m_downloadPath = QDir(downloadDir()).filePath(fileName);
    if (QFile::exists(m_downloadPath)) QFile::remove(m_downloadPath);

    QNetworkRequest request{QUrl{m_downloadUrl}};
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

    const bool isZip = m_downloadPath.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive);
    setStatus(QStringLiteral("更新包已下载，正在准备热更新…"));
    const Error prepareError = PlatformAdapter::instance().prepareHotUpdate(m_downloadPath);
    if (prepareError) {
        // zip 热更新失败时，DMG/安装包兜底：直接打开让用户手动安装
        if (!isZip) {
            if (QDesktopServices::openUrl(QUrl::fromLocalFile(m_downloadPath))) {
                setStatus(QStringLiteral("更新包已打开，请按提示手动完成安装"));
                emit installed();
                return;
            }
        }
        setStatus(prepareError.message());
        emit errorOccurred(status());
        return;
    }
    setHotUpdateReady(true);
    setStatus(QStringLiteral("更新已就绪，点击「重启并完成更新」自动替换并重启"));
    emit installed();
}

void UpdateChecker::restartToUpdate()
{
    if (!m_hotUpdateReady) {
        setStatus(QStringLiteral("请先检查并下载更新"));
        emit errorOccurred(status());
        return;
    }
    const Error restartError = PlatformAdapter::instance().restartToUpdate();
    if (restartError) {
        setStatus(restartError.message());
        emit errorOccurred(status());
        return;
    }
    // 更新脚本已在后台运行（等待本进程退出后替换并重启），现在退出应用
    setStatus(QStringLiteral("正在退出应用并应用更新…"));
    QCoreApplication::exit(0);
}

void UpdateChecker::openReleasePage() const
{
    QDesktopServices::openUrl(QUrl(kReleasesPage));
}

} // namespace pixora
