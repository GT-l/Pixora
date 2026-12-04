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
    const QVersionNumber r = QVersionNumber::fromString(normalizeTagVersion(remote));
    const QVersionNumber l = QVersionNumber::fromString(normalizeTagVersion(local));
    if (r.isNull() || l.isNull()) return false;
    return QVersionNumber::compare(r, l) > 0;
}

QString UpdateChecker::normalizeTagVersion(const QString &tag)
{
    QString v = tag.trimmed();
    if (v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) v = v.mid(1);
    // 预发布（1.5.0-rc.1）与构建号（1.5.0+build2）不参与数值比较：
    // releases/latest 不会返回预发布，Atom 兜底源可能返回，按主干版本处理
    const int cut = v.indexOf(QLatin1Char('-'));
    if (cut >= 0) v = v.left(cut);
    const int plus = v.indexOf(QLatin1Char('+'));
    if (plus >= 0) v = v.left(plus);
    // 非数字主干（如 nightly / latest）视为无有效版本
    if (v.isEmpty() || !v.at(0).isDigit()) return QString();
    return v;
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
    m_triedAtom = false;   // 每次检查都允许走备用通道
    setBusy(true);
    setStatus(QStringLiteral("正在检查更新…"));
    qInfo() << "[Update] 检查更新开始：" << kReleasesApi;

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
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qWarning() << "[Update] 检查请求失败：error =" << error
                   << "httpStatus =" << httpStatus << reply->errorString();
        // API 限流 / 网络异常：改用无频率限制的 releases Atom 源兜底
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
    // C4：tag 统一规范化（v 前缀 / 预发布 / 构建号）再比较，避免解析边界误判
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
    setHotUpdateReady(false);
    emit downloadProgressChanged();
    setStatus(QStringLiteral("正在下载更新…"));

    const QString fileName = QUrl(m_downloadUrl).fileName();
    m_downloadPath = QDir(downloadDir()).filePath(fileName);
    if (QFile::exists(m_downloadPath)) QFile::remove(m_downloadPath);
    qInfo() << "[Update] 开始下载：" << m_downloadUrl << "→" << m_downloadPath;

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
        qWarning() << "[Update] 下载失败：" << error << reply->errorString();
        setStatus(QStringLiteral("下载失败：%1").arg(reply->errorString()));
        emit errorOccurred(status());
        return;
    }

    QSaveFile file(m_downloadPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size() || !file.commit()) {
        qWarning() << "[Update] 保存更新包失败：" << file.errorString() << "路径：" << m_downloadPath;
        setStatus(QStringLiteral("保存更新包失败：%1").arg(file.errorString()));
        emit errorOccurred(status());
        return;
    }
    qInfo() << "[Update] 下载完成：" << body.size() << "字节 →" << m_downloadPath;

    const bool isZip = m_downloadPath.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive);
    setStatus(QStringLiteral("更新包已下载，正在准备热更新…"));
    const Error prepareError = PlatformAdapter::instance().prepareHotUpdate(m_downloadPath);
    if (prepareError) {
        qWarning() << "[Update] 热更新准备失败：" << prepareError.message();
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
    // 更新脚本已在后台运行（等待本进程退出后替换并重启），现在退出应用
    qInfo() << "[Update] 更新脚本已启动（detached），应用即将退出以完成替换";
    setStatus(QStringLiteral("正在退出应用并应用更新…"));
    QCoreApplication::exit(0);
}

void UpdateChecker::tryAtomFeed()
{
    // GitHub Releases 的 Atom 源没有 API 频率限制，作为 API 403/超时的兜底。
    // 只能拿到版本号与发布说明；下载地址按仓库既有资产命名规则推导。
    setBusy(true);
    setStatus(QStringLiteral("正在检查更新…"));
    QNetworkRequest request{QUrl{QStringLiteral("https://github.com/GT-l/Pixora/releases.atom")}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Pixora-Updater/1.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    m_atomReply = m_manager.get(request);
    connect(m_atomReply, &QNetworkReply::finished, this, &UpdateChecker::onAtomFinished);
    QTimer::singleShot(15000, this, [this]() {
        if (m_atomReply) m_atomReply->abort();
    });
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
    // 取第一个 <entry> 里的 tag 链接（Atom 按时间倒序）
    QRegularExpression tagRe(QStringLiteral("/releases/tag/v?([0-9][0-9A-Za-z.\\-]*)"));
    const QRegularExpressionMatch tagMatch = tagRe.match(xml);
    if (!tagMatch.hasMatch()) {
        setStatus(QStringLiteral("检查更新失败：无法解析版本信息"));
        emit errorOccurred(status());
        return;
    }
    // C4：与主通道一致走规范化（预发布后缀不参与比较）
    const QString version = normalizeTagVersion(tagMatch.captured(1));
    if (version.isEmpty()) {
        setStatus(QStringLiteral("更新信息缺少版本号"));
        emit errorOccurred(status());
        return;
    }

    // 发布说明：Atom 的 content 为 HTML，去标签后作为纯文本展示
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
