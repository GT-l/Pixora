#include "UpdateChecker.h"
#include "PlatformAdapter.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVersionNumber>

namespace pixora {
namespace {
const QString kReleasesApi = QStringLiteral("https://api.github.com/repos/GT-l/Pixora/releases/latest");
const QString kReleasesPage = QStringLiteral("https://github.com/GT-l/Pixora/releases/latest");
const QString kCurrentVersion = QStringLiteral(PIXORA_VERSION_STRING);
constexpr int kStallTimeoutMs = 20000;
constexpr int kMaxRetries = 3;
} // namespace

UpdateChecker::UpdateChecker(QObject *parent) : QObject(parent)
{
    setStatus(QStringLiteral("尚未检查更新"));
    m_stallTimer.setSingleShot(true);
    connect(&m_stallTimer, &QTimer::timeout, this, &UpdateChecker::abortDownload);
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
    const QVersionNumber r = QVersionNumber::fromString(normalizeTagVersion(remote));
    const QVersionNumber l = QVersionNumber::fromString(normalizeTagVersion(local));
    if (r.isNull() || l.isNull()) return false;
    return QVersionNumber::compare(r, l) > 0;
}

QString UpdateChecker::normalizeTagVersion(const QString &tag)
{
    QString v = tag.trimmed();
    if (v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) v = v.mid(1);
    const int cut = v.indexOf(QLatin1Char('-'));
    if (cut >= 0) v = v.left(cut);
    const int plus = v.indexOf(QLatin1Char('+'));
    if (plus >= 0) v = v.left(plus);
    if (v.isEmpty() || !v.at(0).isDigit()) return QString();
    return v;
}

QString UpdateChecker::selectUpdateAsset(const QStringList &assetNames)
{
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
#ifdef Q_OS_MACOS
        if (name.endsWith(QStringLiteral(".dmg"), Qt::CaseInsensitive) && installerAsset.isEmpty())
            installerAsset = name;
#endif
    }
    return zipAsset.isEmpty() ? installerAsset : zipAsset;
}

QStringList UpdateChecker::defaultMirrors()
{
    // 直连 GitHub Releases 在国内常被 CDN 重置；镜像仅作为失败后的兜底，
    // 用户可在设置里改 update/mirrors（留空则只走直连）。
    return QStringList() << QStringLiteral("https://ghfast.top/")
                         << QStringLiteral("https://gh-proxy.com/");
}

QString UpdateChecker::applyMirror(const QString &url, const QString &mirrorBase)
{
    QString m = mirrorBase.trimmed();
    if (m.isEmpty()) return url;
    while (m.endsWith(QLatin1Char('/'))) m.chop(1);
    return m + QLatin1Char('/') + url;
}

bool UpdateChecker::looksLikeZip(const QByteArray &head)
{
    return head.size() >= 4
        && (head.startsWith("PK\x03\x04") || head.startsWith("PK\x05\x06") || head.startsWith("PK\x07\x08"));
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
    m_triedAtom = false;
    setBusy(true);
    setStatus(QStringLiteral("正在检查更新…"));
    qInfo() << "[Update] 检查更新开始：" << kReleasesApi;

    QNetworkRequest request{QUrl{kReleasesApi}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.6"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_checkReply = m_manager.get(request);
    connect(m_checkReply, &QNetworkReply::finished, this, &UpdateChecker::onCheckFinished);
    QTimer::singleShot(15000, this, [this]() { if (m_checkReply) m_checkReply->abort(); });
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
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qWarning() << "[Update] 检查请求失败：error =" << error
                   << "httpStatus =" << httpStatus << reply->errorString();
        if (!m_triedAtom) {
            m_triedAtom = true;
            qInfo() << "[Update] 主通道失败，切换 Atom 兜底源";
            tryAtomFeed();
            return;
        }
        if (httpStatus == 403)
            setStatus(QStringLiteral("检查更新失败：GitHub 访问受限（API 与 Atom 均不可用）"));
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
    const QString version = normalizeTagVersion(tag);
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
        qInfo() << "[Update] 发现新版本：" << version << "（当前" << kCurrentVersion
                << "），下载地址：" << (m_downloadUrl.isEmpty() ? QStringLiteral("不可用") : m_downloadUrl);
        setStatus(m_downloadUrl.isEmpty()
                      ? QStringLiteral("发现新版本 %1，但当前平台更新包暂不可用").arg(version)
                      : QStringLiteral("发现新版本 %1，可下载并自动更新").arg(version));
    } else {
        qInfo() << "[Update] 已是最新版本：" << kCurrentVersion << "（远端" << version << "）";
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
    m_downloadBase = 0;
    m_retryCount = 0;
    m_expectingRange = false;
    setHotUpdateReady(false);
    emit downloadProgressChanged();
    setStatus(QStringLiteral("正在下载更新…"));

    m_downloadPath = QDir(downloadDir()).filePath(QUrl(m_downloadUrl).fileName());
    if (QFile::exists(m_downloadPath)) QFile::remove(m_downloadPath);
    QSettings settings;
    m_mirrors = settings.value(QStringLiteral("update/mirrors"), defaultMirrors()).toStringList();

    qInfo() << "[Update] 开始下载：" << m_downloadUrl << "→" << m_downloadPath
            << "镜像数：" << m_mirrors.size();
    startDownload(0);
}

void UpdateChecker::startDownload(qint64 offset)
{
    QString url = m_downloadUrl;
    if (m_retryCount > 0 && !m_mirrors.isEmpty()) {
        const int idx = (m_retryCount - 1) % m_mirrors.size();
        url = applyMirror(m_downloadUrl, m_mirrors.at(idx));
    }
    QNetworkRequest request{QUrl{url}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.6"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    if (offset > 0) {
        request.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(offset) + QByteArray("-"));
    }
    m_expectingRange = offset > 0;
    m_downloadBase = offset;

    m_downloadReply = m_manager.get(request);
    connect(m_downloadReply, &QNetworkReply::readyRead, this, &UpdateChecker::onDownloadReadyRead);
    connect(m_downloadReply, &QNetworkReply::downloadProgress,
            this, &UpdateChecker::onDownloadProgress);
    connect(m_downloadReply, &QNetworkReply::finished,
            this, &UpdateChecker::onDownloadFinished);
    m_stallTimer.start(kStallTimeoutMs);
    qInfo() << "[Update] 下载请求：" << url << "offset =" << offset;
}

void UpdateChecker::abortDownload()
{
    if (!m_downloadReply) return;
    qWarning() << "[Update] 下载 20 秒无数据，中止当前连接并重试";
    m_downloadReply->abort();
}

void UpdateChecker::onDownloadReadyRead()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply || reply != m_downloadReply) return;
    m_stallTimer.start(kStallTimeoutMs);
    const QByteArray bytes = reply->readAll();
    if (bytes.isEmpty()) return;

    if (!m_partFile.isOpen()) {
        m_partFile.setFileName(m_downloadPath);
        const auto mode = QIODevice::WriteOnly | QIODevice::Unbuffered
                        | (m_downloadBase > 0 ? QIODevice::Append : QIODevice::Truncate);
        if (!m_partFile.open(mode)) {
            qWarning() << "[Update] 打开更新包失败：" << m_partFile.errorString();
            reply->abort();
            return;
        }
    }
    if (m_partFile.write(bytes) != bytes.size()) {
        qWarning() << "[Update] 写入更新包失败：" << m_partFile.errorString();
        reply->abort();
        return;
    }
    m_downloaded = m_downloadBase + m_partFile.size();
    emit downloadProgressChanged();
}

void UpdateChecker::onDownloadProgress(qint64 received, qint64 total)
{
    Q_UNUSED(received)
    // Range 续传时 total 只是本次响应剩余字节数，加上已落盘偏移才是总大小
    m_total = total > 0 ? total + m_downloadBase : 0;
    emit downloadProgressChanged();
}

void UpdateChecker::onDownloadFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) return;
    m_stallTimer.stop();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError error = reply->error();
    const QString errorText = reply->errorString();
    const bool rangeIgnored = m_expectingRange && httpStatus == 200;
    reply->deleteLater();
    if (m_downloadReply == reply) m_downloadReply = nullptr;
    if (m_partFile.isOpen()) m_partFile.close();

    if (rangeIgnored) {
        // 服务器忽略 Range：从头重下，丢弃半成品
        QFile::remove(m_downloadPath);
        qWarning() << "[Update] 服务器忽略 Range，从头重下";
    }

    if (error != QNetworkReply::NoError || rangeIgnored) {
        qint64 offset = QFileInfo(m_downloadPath).size();
        if (m_retryCount < kMaxRetries) {
            ++m_retryCount;
            setStatus(QStringLiteral("下载中断，正在重试 %1/%2…").arg(m_retryCount).arg(kMaxRetries));
            qInfo() << "[Update] 重试下载：" << m_retryCount << "offset =" << offset
                    << "error =" << error << errorText;
            QTimer::singleShot(600 * m_retryCount, this, [this, offset]() { startDownload(offset); });
            return;
        }
        setBusy(false);
        qWarning() << "[Update] 下载最终失败：" << error << errorText;
        setStatus(QStringLiteral("下载失败：%1").arg(errorText));
        emit errorOccurred(status());
        return;
    }

    if (httpStatus < 200 || httpStatus >= 300) {
        setBusy(false);
        setStatus(QStringLiteral("下载失败：HTTP %1").arg(httpStatus));
        emit errorOccurred(status());
        return;
    }

    QFile f(m_downloadPath);
    if (!f.open(QIODevice::ReadOnly)) {
        setBusy(false);
        setStatus(QStringLiteral("保存更新包失败：%1").arg(f.errorString()));
        emit errorOccurred(status());
        return;
    }
    const QByteArray head = f.read(4);
    const qint64 size = f.size();
    f.close();
    if (size < 1024 * 1024 || !looksLikeZip(head)) {
        setBusy(false);
        qWarning() << "[Update] 更新包校验失败：size =" << size << "head =" << head.toHex();
        setStatus(QStringLiteral("下载内容不是有效更新包，请稍后重试"));
        emit errorOccurred(status());
        return;
    }
    m_downloaded = size;
    m_total = size;
    emit downloadProgressChanged();

    qInfo() << "[Update] 下载完成：" << size << "字节 →" << m_downloadPath;
    setStatus(QStringLiteral("更新包已下载，正在准备热更新…"));
    const Error prepareError = PlatformAdapter::instance().prepareHotUpdate(m_downloadPath);
    if (prepareError) {
        qWarning() << "[Update] 热更新准备失败：" << prepareError.message();
        const bool isZip = m_downloadPath.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive);
        if (!isZip && QDesktopServices::openUrl(QUrl::fromLocalFile(m_downloadPath))) {
            setStatus(QStringLiteral("更新包已打开，请按提示手动完成安装"));
            emit installed();
            return;
        }
        setStatus(prepareError.message());
        emit errorOccurred(status());
        return;
    }
    qInfo() << "[Update] 热更新就绪，等待用户重启应用";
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
        qWarning() << "[Update] 启动更新脚本失败：" << restartError.message();
        setStatus(restartError.message());
        emit errorOccurred(status());
        return;
    }
    qInfo() << "[Update] 更新脚本已启动（detached），应用即将退出以完成替换";
    setStatus(QStringLiteral("正在退出应用并应用更新…"));
    QCoreApplication::exit(0);
}

void UpdateChecker::tryAtomFeed()
{
    setBusy(true);
    setStatus(QStringLiteral("正在检查更新…"));
    QNetworkRequest request{QUrl{QStringLiteral("https://github.com/GT-l/Pixora/releases.atom")}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.6"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_atomReply = m_manager.get(request);
    connect(m_atomReply, &QNetworkReply::finished, this, &UpdateChecker::onAtomFinished);
    QTimer::singleShot(15000, this, [this]() { if (m_atomReply) m_atomReply->abort(); });
}

void UpdateChecker::onAtomFinished()
{
    setBusy(false);
    QNetworkReply *reply = m_atomReply;
    m_atomReply = nullptr;
    if (!reply) return;
    const QByteArray body = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
        qWarning() << "[Update] Atom 兜底源也失败：" << reply->errorString();
        setStatus(QStringLiteral("检查更新失败：GitHub 访问受限，请检查网络或代理"));
        emit errorOccurred(status());
        return;
    }

    const QString xml = QString::fromUtf8(body);
    QRegularExpression tagRe(QStringLiteral("/releases/tag/v?([0-9][0-9A-Za-z.\\-]*)"));
    const QRegularExpressionMatch tagMatch = tagRe.match(xml);
    if (!tagMatch.hasMatch()) {
        setStatus(QStringLiteral("检查更新失败：无法解析版本信息"));
        emit errorOccurred(status());
        return;
    }
    const QString version = normalizeTagVersion(tagMatch.captured(1));
    if (version.isEmpty()) {
        setStatus(QStringLiteral("更新信息缺少版本号"));
        emit errorOccurred(status());
        return;
    }

    QString notes;
    const int contentStart = xml.indexOf(QStringLiteral("<content"));
    if (contentStart >= 0) {
        const int gt = xml.indexOf(QLatin1Char('>'), contentStart);
        const int end = xml.indexOf(QStringLiteral("</content>"), gt);
        if (gt > 0 && end > gt) {
            notes = xml.mid(gt + 1, end - gt - 1);
            notes.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
            notes.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
            notes.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
            notes.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            notes = notes.trimmed();
        }
    }

    m_latestVersion = version;
    m_releaseNotes = notes;
    m_updateAvailable = isNewer(version, kCurrentVersion);
    emit updateAvailableChanged();

#ifdef Q_OS_MACOS
    const QString assetName = QStringLiteral("Pixora-%1-macOS-arm64.zip").arg(version);
#else
    const QString assetName = QStringLiteral("Pixora-%1-Windows-x64.zip").arg(version);
#endif
    m_downloadUrl = QStringLiteral("https://github.com/GT-l/Pixora/releases/download/v%1/%2")
                        .arg(version, assetName);

    if (m_updateAvailable)
        setStatus(QStringLiteral("发现新版本 %1，可下载并自动更新").arg(version));
    else
        setStatus(QStringLiteral("已是最新版本（%1）").arg(kCurrentVersion));
}

void UpdateChecker::openReleasePage() const
{
    QDesktopServices::openUrl(QUrl(kReleasesPage));
}

} // namespace pixora
