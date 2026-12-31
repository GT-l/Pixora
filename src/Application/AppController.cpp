#include "AppController.h"
#include "PreviewImageProvider.h"
#include "ColorProfile.h"
#include "Database.h"
#include "ExifReader.h"
#include "FileOperations.h"
#include "FileScanner.h"
#include "PhotoFormats.h"
#include "FilterModel.h"
#include "FolderTreeModel.h"
#include "ImageCache.h"
#include "Organizer.h"
#include "PhotoLibrary.h"
#include "PhotoRepository.h"
#include "XmpMetadata.h"
#include "PlatformAdapter.h"
#include "ReviewEngine.h"
#include "UpdateChecker.h"

#include <QColor>
#include <QTimer>
#include <QDirIterator>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace pixora {

namespace {

// 把用户输入（含 ~、file:// URL、相对路径）统一成绝对目录路径。
QString normalizeFolderText(QString text)
{
    text = text.trimmed();
    if (text.isEmpty()) return QDir::homePath();
    if (text.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        const QUrl url(text);
        if (url.isLocalFile()) text = url.toLocalFile();
    }
    if (text == QStringLiteral("~")) {
        text = QDir::homePath();
    } else if (text.startsWith(QStringLiteral("~/"))) {
        text = QDir::homePath() + text.mid(1);
    }
    const QFileInfo fi(text);
    if (!fi.isAbsolute()) text = QDir::home().filePath(text);
    return QDir::cleanPath(QDir(text).absolutePath());
}

QStringList imageNameFilters()
{
    QStringList filters;
    for (const QString &ext : FileScanner::supportedExtensions())
        filters << QStringLiteral("*.%1").arg(ext);
    return filters;
}

} // namespace

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_scanner(new FileScanner(this))
    , m_folderTree(new FolderTreeModel(this))
    , m_library(new PhotoLibrary(this))
    , m_filter(new FilterModel(this))
    , m_review(new ReviewEngine(this))
    , m_organizer(new Organizer(this))
    , m_images(new ImageCache(this))
    , m_updater(new UpdateChecker(this))
{
    // 初始化数据库
    const Error dbErr = Database::instance().open(PlatformAdapter::instance().databasePath());
    if (dbErr) setError(dbErr.message());

    m_images->configure(PlatformAdapter::instance().thumbnailDir());
    m_filter->setSourceModel(m_library);

    QSettings settings;
    const QString savedAccent = settings.value(QStringLiteral("ui/accent"), m_themeAccent).toString();
    if (QColor(savedAccent).isValid()) m_themeAccent = savedAccent;
    m_reviewEndAction = qBound(static_cast<int>(ReviewLoop),
                               settings.value(QStringLiteral("review/endAction"),
                                              static_cast<int>(ReviewLoop)).toInt(),
                               static_cast<int>(ReviewNextFolder));
    m_pairProcessing = settings.value(QStringLiteral("photos/pairProcessing"), false).toBool();
    m_pairTarget = qBound(static_cast<int>(PairBoth),
                          settings.value(QStringLiteral("photos/pairTarget"),
                                         static_cast<int>(PairBoth)).toInt(),
                          static_cast<int>(PairRawOnly));
    m_library->setPairTarget(effectivePairTarget());
    m_review->setUseCompanionRatings(effectivePairTarget() == PairRawOnly);
    m_reviewHintsDismissed = settings.value(QStringLiteral("review/hintsDismissed"), false).toBool();
    // 标记方式可多选；缺省保持老行为（右键 + 数字键盘），底部工作台不打扰老用户。
    const QStringList savedMethods = settings.value(QStringLiteral("review/markMethods"))
                                         .toStringList();
    m_reviewMarkMethods = savedMethods.isEmpty()
                              ? (QStringList() << QStringLiteral("rightClick")
                                               << QStringLiteral("numberPad"))
                              : savedMethods;
    loadRecentFolders();

    connect(m_scanner, &FileScanner::finished, this, &AppController::onScanFinished);
    connect(m_scanner, &FileScanner::cancelled, this, [this]() {
        m_scanning = false;
        emit scanningChanged();
    });
    // 0 字节坏文件被扫描跳过：记住数量，扫描完成后在状态栏如实告知用户
    connect(m_scanner, &FileScanner::emptyFilesSkipped, this, [this](int count) {
        m_skippedEmptyFiles = count;
    });
    connect(m_images, &ImageCache::imageReady, this, &AppController::onImageReady);
    connect(m_images, &ImageCache::imageFailed, this, [this](const QString &photoId, const QString &error, bool highRes) {
        if (highRes) {
            m_previewKeys.insert(photoId, -1);
            ++m_thumbnailVersion;
            emit thumbnailsReady();
        }
        // 落日志：解码失败必须可追溯（状态栏一闪而过看不到）
        qWarning() << "图片解码失败:" << photoId << error;
        setStatus(error);
    });
    connect(m_library, &PhotoLibrary::errorOccurred, this, &AppController::setError);
    connect(m_updater, &UpdateChecker::errorOccurred, this, &AppController::setError);
    connect(m_review, &ReviewEngine::errorOccurred, this, &AppController::setError);
    // 审阅状态（保留/剔除）实时同步到主界面模型：网格徽标与预览状态即时刷新
    connect(m_review, &ReviewEngine::photoStateChanged, this,
            [this](const QString &photoId, int state) {
                m_library->applyReviewState(photoId, state);
            });
    connect(m_images, &ImageCache::pendingTasksChanged, this,
            [this](int pending) { emit pendingImageTasksChanged(pending); });
    connect(m_organizer, &Organizer::progress, this, [this](int done, int total) {
        setStatus(QStringLiteral("整理中 %1/%2").arg(done).arg(total));
    });

    setStatus(QStringLiteral("就绪 · 请打开照片文件夹"));
}

AppController::~AppController() = default;

QString AppController::appName() const { return QStringLiteral("城淵镜"); }
QString AppController::themeAccent() const { return m_themeAccent; }

void AppController::setThemeAccent(const QString &color)
{
    const QColor c(color);
    if (!c.isValid() || color == m_themeAccent) return;
    m_themeAccent = color;
    QSettings settings;
    settings.setValue(QStringLiteral("ui/accent"), m_themeAccent);
    emit themeAccentChanged();
}

QString AppController::appVersion() const { return QStringLiteral(PIXORA_VERSION_STRING); }
QString AppController::platform() const { return PlatformAdapter::instance().platformName(); }
QString AppController::currentFolder() const { return m_currentFolder; }
QObject *AppController::folders() const { return m_folderTree; }
QObject *AppController::photos() const { return m_library; }
QObject *AppController::filtered() const { return m_filter; }
QObject *AppController::review() const { return m_review; }
QObject *AppController::updater() const { return m_updater; }
bool AppController::scanning() const { return m_scanning; }
int AppController::scanProgress() const { return m_scanProgress; }
int AppController::thumbnailVersion() const { return m_thumbnailVersion; }
QString AppController::status() const { return m_status; }
QString AppController::modifier() const { return PlatformAdapter::instance().keyModifierName(); }
int AppController::reviewEndAction() const { return m_reviewEndAction; }

bool AppController::pairProcessing() const { return m_pairProcessing; }
int AppController::pairTarget() const { return m_pairTarget; }

int AppController::pendingImageTasks() const { return m_images->pendingTasks(); }

int AppController::reviewEditRow()
{
    const int row = m_library->rowForId(m_review->currentPhotoId());
    if (row < 0) {
        setError(m_scanning ? QStringLiteral("正在恢复照片列表，请加载完成后重新标记")
                            : QStringLiteral("当前审阅照片已不可用，请重新打开文件夹"));
    }
    return row;
}

void AppController::reviewSetRating(int rating)
{
    const int row = reviewEditRow();
    if (row < 0) return;
    m_review->setRatingForId(m_review->currentPhotoId(), rating);
    m_library->applyRating(row, rating);
}

void AppController::reviewSetColor(int color)
{
    const int row = reviewEditRow();
    if (row < 0) return;
    m_review->setColorForId(m_review->currentPhotoId(), color);
    m_library->applyColor(row, color);
}

void AppController::setPairProcessing(bool enabled)
{
    if (m_pairProcessing == enabled) return;
    m_pairProcessing = enabled;
    m_library->setPairTarget(effectivePairTarget());
    m_review->setUseCompanionRatings(effectivePairTarget() == PairRawOnly);
    QSettings settings;
    settings.setValue(QStringLiteral("photos/pairProcessing"), enabled);
    emit pairProcessingChanged();
    // 配对发生在扫描结果上：切换开关后重扫当前文件夹立即生效
    if (!m_currentFolder.isEmpty()) refresh();
}

void AppController::setPairTarget(int target)
{
    const int value = qBound(static_cast<int>(PairBoth), target,
                             static_cast<int>(PairRawOnly));
    if (m_pairTarget == value) return;
    m_pairTarget = value;
    m_library->setPairTarget(effectivePairTarget());
    m_review->setUseCompanionRatings(effectivePairTarget() == PairRawOnly);
    QSettings settings;
    settings.setValue(QStringLiteral("photos/pairTarget"), value);
    emit pairTargetChanged();
    // 仅 RAW 模式下星级权威来源换成伴生文件，重扫当前文件夹即时生效。
    if (!m_currentFolder.isEmpty()) refresh();
}

void AppController::setReviewEndAction(int action)
{
    const int value = qBound(static_cast<int>(ReviewLoop), action,
                             static_cast<int>(ReviewNextFolder));
    if (m_reviewEndAction == value) return;
    m_reviewEndAction = value;
    QSettings settings;
    settings.setValue(QStringLiteral("review/endAction"), value);
    emit reviewEndActionChanged();
}

bool AppController::reviewHintsDismissed() const { return m_reviewHintsDismissed; }

void AppController::setReviewHintsDismissed(bool dismissed)
{
    if (m_reviewHintsDismissed == dismissed) return;
    m_reviewHintsDismissed = dismissed;
    QSettings settings;
    settings.setValue(QStringLiteral("review/hintsDismissed"), dismissed);
    emit reviewHintsDismissedChanged();
}

QStringList AppController::reviewMarkMethods() const { return m_reviewMarkMethods; }

// 白名单约束：避免 QSettings 被手工改坏后出现「所有方式都不可用」或未知键污染 UI。
void AppController::setReviewMarkMethods(const QStringList &methods)
{
    static const QStringList allowed = {
        QStringLiteral("rightClick"), QStringLiteral("numberPad"), QStringLiteral("bottomBar")
    };
    QStringList cleaned;
    for (const QString &method : methods) {
        if (allowed.contains(method) && !cleaned.contains(method)) cleaned << method;
    }
    if (cleaned.isEmpty()) cleaned << QStringLiteral("rightClick");   // 至少保留一种方式
    if (cleaned == m_reviewMarkMethods) return;
    m_reviewMarkMethods = cleaned;
    QSettings settings;
    settings.setValue(QStringLiteral("review/markMethods"), cleaned);
    emit reviewMarkMethodsChanged();
}

bool AppController::reviewMarkMethodEnabled(const QString &method) const
{
    return m_reviewMarkMethods.contains(method);
}

void AppController::toggleReviewMarkMethod(const QString &method)
{
    QStringList next = m_reviewMarkMethods;
    if (next.contains(method)) next.removeAll(method);
    else next << method;
    setReviewMarkMethods(next);
}

void AppController::setStatus(const QString &status)
{
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

void AppController::setError(const QString &message)
{
    m_lastError = message;
    emit errorOccurred(message);
}

bool AppController::openFolder(const QString &path)
{
    const QString folder = normalizeFolderText(path);
    if (folder.isEmpty() || !QDir(folder).exists()) {
        setError(QStringLiteral("文件夹不存在：%1").arg(path));
        return false;
    }
    const QFileInfo folderInfo(folder);
    if (!folderInfo.isReadable()) {
        // macOS TCC：直接拼路径访问「桌面 / 文稿 / 下载」等受保护目录会被拒绝。
        // 通过系统文件夹选择器（NSOpenPanel）选择可由用户意图授权，之后即可正常读取。
        setError(QStringLiteral("macOS 拒绝访问该文件夹：%1\n"
                                "请点击「打开文件夹」，在系统选择器中重新选择该目录以授权 Pixora。")
                     .arg(folder));
        return false;
    }
    m_images->cancelPending();
    m_thumbKeys.clear();
    m_previewKeys.clear();
    m_currentFolder = folder;
    emit currentFolderChanged();
    pushRecentFolder(folder);

    m_folderTree->setRoot(m_currentFolder);
    m_folderTree->refreshCounts();

    m_scanning = true;
    m_scanProgress = 0;
    emit scanningChanged();
    emit scanProgressChanged();
    setStatus(QStringLiteral("正在扫描 %1 …").arg(m_currentFolder));
    m_skippedEmptyFiles = 0;
    m_scanOverlapsWrites = m_library->hasPendingWrites();
    m_scanRevision = m_library->editRevision();
    m_scanner->scan(m_currentFolder, false);
    return true;
}

void AppController::refresh()
{
    if (!m_currentFolder.isEmpty()) openFolder(m_currentFolder);
}

void AppController::navigateFolder(const QString &path)
{
    openFolder(path);
}

QVariantList AppController::places() const
{
    QVariantList result;
    const auto appendPlace = [&result](const QString &name, const QString &path, const QString &kind) {
        const QFileInfo fi(path);
        if (path.isEmpty() || !fi.exists() || !fi.isDir()) return;
        QVariantMap place;
        place.insert(QStringLiteral("name"), name);
        place.insert(QStringLiteral("path"), QDir::cleanPath(fi.absoluteFilePath()));
        place.insert(QStringLiteral("kind"), kind);
        result.append(place);
    };

    appendPlace(QStringLiteral("主目录"), QDir::homePath(), QStringLiteral("home"));
    appendPlace(QStringLiteral("桌面"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), QStringLiteral("desktop"));
    appendPlace(QStringLiteral("下载"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), QStringLiteral("download"));
    appendPlace(QStringLiteral("图片"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), QStringLiteral("pictures"));
    appendPlace(QStringLiteral("文稿"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), QStringLiteral("documents"));
    appendPlace(QStringLiteral("影片"), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation), QStringLiteral("movies"));

#ifdef Q_OS_WIN
    const QFileInfoList drives = QDir::drives();
    for (const QFileInfo &drive : drives) {
        const QString root = QDir::cleanPath(drive.absoluteFilePath());
        appendPlace(QStringLiteral("本地磁盘 %1").arg(root.left(2)), root, QStringLiteral("drive"));
    }
#else
    appendPlace(QStringLiteral("Macintosh HD"), QStringLiteral("/"), QStringLiteral("drive"));
    const QDir volumes(QStringLiteral("/Volumes"));
    const QStringList volumeNames = volumes.entryList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name | QDir::IgnoreCase);
    for (const QString &name : volumeNames) {
        const QFileInfo volumeInfo(volumes.filePath(name));
        // /Volumes/Macintosh HD 之类只是根卷的符号链接，避免重复
        if (volumeInfo.isSymLink()) continue;
        appendPlace(name, volumeInfo.absoluteFilePath(), QStringLiteral("volume"));
    }
#endif
    return result;
}

QVariantList AppController::folderEntries(const QString &path) const
{
    QVariantList result;
    const QString folder = expandPath(path);
    const QDir dir(folder);
    if (!dir.exists()) return result;

    const QFileInfoList subDirs = dir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name | QDir::IgnoreCase);
    const QStringList filters = imageNameFilters();
    for (const QFileInfo &fi : subDirs) {
        const QString subPath = QDir::cleanPath(fi.absoluteFilePath());
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), fi.fileName());
        entry.insert(QStringLiteral("path"), subPath);
        // macOS 受保护目录在用户通过系统选择器授权前不主动枚举，避免打开导入器就弹权限框
        entry.insert(QStringLiteral("photoCount"),
                     FileScanner::isTccProtectedFolder(subPath)
                         ? -1
                         : QDir(subPath).entryList(filters, QDir::Files | QDir::Readable,
                                                   QDir::NoSort).size());
        result.append(entry);
    }
    return result;
}

QString AppController::parentPath(const QString &path) const
{
    const QString folder = expandPath(path);
    QDir dir(folder);
    if (!dir.cdUp()) return folder;
    return QDir::cleanPath(dir.absolutePath());
}

QString AppController::homePath() const { return QDir::homePath(); }

QString AppController::expandPath(const QString &path) const { return normalizeFolderText(path); }

bool AppController::pathIsDir(const QString &path) const
{
    const QFileInfo fi(expandPath(path));
    return fi.exists() && fi.isDir();
}

int AppController::photoCountInFolder(const QString &path) const
{
    const QDir dir(expandPath(path));
    if (!dir.exists()) return 0;
    return dir.entryList(imageNameFilters(), QDir::Files | QDir::Readable, QDir::NoSort).size();
}

bool AppController::importDroppedPaths(const QStringList &paths)
{
    QStringList folders;
    QStringList files;
    for (const QString &raw : paths) {
        const QString path = expandPath(raw);
        const QFileInfo fi(path);
        if (fi.isDir()) folders << path;
        else if (fi.isFile()) files << path;
    }

    if (!folders.isEmpty()) {
        setStatus(QStringLiteral("正在导入拖入的文件夹…"));
        return openFolder(folders.first());
    }
    if (files.isEmpty()) {
        setError(QStringLiteral("没有识别到可导入的文件夹或照片"));
        return false;
    }

    // 拖入图片文件：打开其所在文件夹，并自动选中这些照片
    const QString targetDir = QFileInfo(files.first()).absolutePath();
    m_pendingSelection.clear();
    for (const QString &file : files) {
        if (QFileInfo(file).absolutePath() == targetDir)
            m_pendingSelection << QDir::cleanPath(file);
    }
    setStatus(QStringLiteral("正在导入拖入的 %1 张照片…").arg(m_pendingSelection.size()));
    return openFolder(targetDir);
}

void AppController::onScanFinished(const QVector<PhotoRecord> &photos, const pixora::Error &error)
{
    // 若后台扫描与评级写入重叠，重新读取已提交的 XMP 和最新文件身份。
    if (!error && (m_scanOverlapsWrites || m_scanRevision != m_library->editRevision())) {
        m_library->finishWrites();
        m_scanRevision = m_library->editRevision();
        m_scanOverlapsWrites = false;
        m_skippedEmptyFiles = 0;
        m_scanner->scan(m_currentFolder, false);
        return;
    }
    m_scanning = false;
    emit scanningChanged();

    if (error) {
        setError(error.message());
        setStatus(QStringLiteral("扫描失败"));
        return;
    }

    PhotoRepository repo;
    QVector<PhotoRecord> merged = photos;
    // 协同处理：同名 JPG+RAW 配对成组（RAW 被吸收进 JPEG 记录，预览只显示一张）
    int pairedRaw = 0;
    if (m_pairProcessing) {
        const int before = merged.size();
        applyPairing(merged);
        pairedRaw = before - merged.size();
    }
    // 内嵌 XMP 会改变文件大小和修改时间。恢复同一目录的审阅时沿用会话 ID，
    // 让星级、颜色、剔除结果仍能定位到刷新后的模型行。只关联原路径和相同尺寸。
    if (m_review->active() && m_review->sourceFolder() == m_currentFolder) {
        QHash<QString, QString> ids;
        const auto collect = [&ids](const QVector<PhotoRecord> &records) {
            for (const auto &photo : records) ids.insert(photo.path, photo.id);
        };
        collect(m_review->queue());
        collect(m_review->rejectedPhotos());
        for (auto &photo : merged) {
            const auto id = ids.value(photo.path);
            if (id.isEmpty() || id == photo.id) continue;
            const auto previous = repo.findById(id);
            if (previous.width == photo.width && previous.height == photo.height &&
                previous.format == photo.format && previous.companionPath == photo.companionPath)
                photo.id = id;
        }
    }
    // 索引保留主图自己的星级，避免修改颜色或审阅状态时把 RAW 星级写入 JPG。
    for (const auto &photo : merged) repo.upsert(photo);
    if (pairedRaw && effectivePairTarget() == PairRawOnly) {
        QHash<QString, int> ratings;
        for (const auto &photo : photos) ratings.insert(photo.path, photo.rating);
        for (PhotoRecord &p : merged) {
            if (!p.companionPath.isEmpty())
                p.rating = ratings.value(p.companionPath);
        }
    }

    m_library->setPhotos(merged);
    applyPendingSelection();
    m_scanProgress = merged.size();
    emit scanProgressChanged();
    QString loadedText = pairedRaw > 0
                  ? QStringLiteral("已加载 %1 张照片（协同处理合并 %2 个同名 RAW）· %3")
                        .arg(merged.size()).arg(pairedRaw).arg(m_currentFolder)
                  : QStringLiteral("已加载 %1 张照片 · %2").arg(merged.size()).arg(m_currentFolder);
    if (m_skippedEmptyFiles > 0) {
        loadedText += QStringLiteral(" · 已跳过 %1 个 0 字节空文件（无法解析）").arg(m_skippedEmptyFiles);
        m_skippedEmptyFiles = 0;
    }
    setStatus(loadedText);
    seedThumbnailsFromCache();

    // 审阅模式「切换到下一个文件夹」：扫描完成后自动进入新文件夹的审阅
    if (m_pendingReviewAll) {
        m_pendingReviewAll = false;
        QStringList ids;
        ids.reserve(merged.size());
        for (const PhotoRecord &photo : merged) ids << photo.id;
        if (!ids.isEmpty()) enterReview(ids);
    }
}

void AppController::applyPendingSelection()
{
    if (m_pendingSelection.isEmpty()) return;
    QSet<QString> wanted;
    for (const QString &path : m_pendingSelection)
        wanted.insert(QDir::cleanPath(path));
    m_pendingSelection.clear();

    const QVector<PhotoRecord> all = m_library->photos();
    for (int row = 0; row < all.size(); ++row) {
        if (wanted.contains(QDir::cleanPath(all.at(row).path)))
            m_library->toggleSelection(row);
    }
}

void AppController::seedThumbnailsFromCache()
{
    // 优先从磁盘缓存加载，未命中的交给异步解码；避免一次性解码全部原图
    const QVector<PhotoRecord> all = m_library->photos();
    const int limit = qMin(all.size(), 60);   // 首屏只处理有限数量
    for (int i = 0; i < limit; ++i)
        m_images->requestThumbnail(all.at(i), QSize(320, 320));
}

void AppController::onImageReady(const QString &photoId, const QImage &image, bool highRes)
{
    // 内存重复命中不触发重绘，缓存淘汰后解码的同尺寸图片仍可刷新。
    auto &keys = highRes ? m_previewKeys : m_thumbKeys;
    if (keys.value(photoId) == image.cacheKey()) return;
    keys.insert(photoId, image.cacheKey());
    if (m_refreshQueued) return;
    m_refreshQueued = true;
    QTimer::singleShot(16, this, [this]() {
        m_refreshQueued = false;
        ++m_thumbnailVersion;
        emit thumbnailsReady();
    });
}

bool AppController::flushEdits()
{
    if (m_library->finishWrites()) return true;
    setError(QStringLiteral("部分评级或颜色未能写入。请检查文件权限后重新标记，或刷新目录重新读取已保存的值。"));
    return false;
}

bool AppController::confirmReview()
{
    return flushEdits() && m_review->confirm();
}

bool AppController::enterReview(const QStringList &photoIds)
{
    if (!flushEdits()) return false;
    if (!m_review->start(photoIds, m_currentFolder)) return false;
    emit reviewRequested();
    return true;
}

bool AppController::enterReviewAll()
{
    const QStringList ids = m_filter->visibleIds();
    return enterReview(ids);
}

bool AppController::resumeReview()
{
    if (!flushEdits()) return false;
    if (!m_review->resume()) return false;
    const QString folder = m_review->sourceFolder();
    bool rescan = folder != m_currentFolder;
    if (!rescan) {
        // 即使当前位置未变，队列中其他照片的内嵌标记也可能改变了扫描 ID。
        const auto queue = m_review->queue();
        for (const auto &photo : queue) {
            if (m_library->rowForId(photo.id) < 0) {
                rescan = true;
                break;
            }
        }
    }
    if (!folder.isEmpty() && rescan && !openFolder(folder)) {
        m_review->close();
        return false;
    }
    emit reviewRequested();
    return true;
}

void AppController::reviewNext()
{
    if (!m_review->active()) return;
    if (m_review->currentIndex() < m_review->total() - 1) {
        m_review->next();
        return;
    }
    advancePastReviewEnd();
}

void AppController::reviewPrevious()
{
    if (!m_review->active()) return;
    m_review->previous();
}

void AppController::reviewKeep()
{
    if (!m_review->active()) return;
    const bool wasLast = m_review->currentIndex() >= m_review->total() - 1;
    if (m_review->keep() && wasLast) advancePastReviewEnd();
}

void AppController::advancePastReviewEnd()
{
    if (m_reviewEndAction == ReviewLoop) {
        m_review->nextWrapping();
        return;
    }

    const QString next = nextFolderWithPhotos(m_currentFolder);
    if (next.isEmpty()) {
        setStatus(QStringLiteral("已经是最后一个包含照片的文件夹"));
        return;
    }
    // 先保存当前审阅进度（exit 不会删除任何文件），再切换到下一个文件夹
    if (!m_review->exit()) return;
    m_pendingReviewAll = true;
    if (!openFolder(next)) m_pendingReviewAll = false;
}

QString AppController::nextFolderWithPhotos(const QString &currentFolder) const
{
    if (currentFolder.isEmpty()) return QString();

    const QFileInfo currentInfo(currentFolder);
    QDir parent = currentInfo.dir();
    if (!parent.exists()) return QString();

    const QString current = QDir::cleanPath(currentInfo.absoluteFilePath());
    const QFileInfoList siblings = parent.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name | QDir::IgnoreCase);

    const bool currentProtected = FileScanner::isTccProtectedFolder(current);
    bool foundCurrent = false;
    for (const QFileInfo &fi : siblings) {
        const QString path = QDir::cleanPath(fi.absoluteFilePath());
        if (!foundCurrent) {
            if (path == current) foundCurrent = true;
            continue;
        }
        // 当前目录本身未获授权时，不主动枚举受保护的同级目录（避免切换时弹权限框）
        if (!currentProtected && FileScanner::isTccProtectedFolder(path)) continue;
        // 查找下一个非空文件夹只需第一个匹配项。
        QDirIterator files(path, imageNameFilters(), QDir::Files | QDir::Readable);
        if (files.hasNext()) return path;
    }
    return QString();
}

void AppController::requestThumbnail(const QString &photoId, int size)
{
    PhotoRepository repo;
    const PhotoRecord p = repo.findById(photoId);
    if (!p.id.isEmpty()) m_images->requestThumbnail(p, QSize(size, size));
}

void AppController::requestPreview(const QString &photoId)
{
    PhotoRepository repo;
    PhotoRecord p = repo.findById(photoId);
    if (p.id.isEmpty()) return;
    // 老版本数据库可能残留 0×0（扫描时 QImageReader 解码失败）。
    // 每次打开预览都尝试从文件头补尺寸，补成功后走模型 dataChanged 即时刷新。
    if (p.width <= 0 || p.height <= 0) {
        int orientation = 1;
        const QSize size = ExifReader::pixelSize(p.path, &orientation);
        if (size.isValid()) {
            p.width = size.width();
            p.height = size.height();
            m_library->applyPixelSize(photoId, p.width, p.height);
        }
    }
    m_images->requestPreview(p);

    // 预先解码相邻照片：向左/右切换时直接命中缓存，不再等待
    const int row = m_library->rowForId(photoId);
    if (row < 0) return;
    const QVector<PhotoRecord> photos = m_library->photos();
    for (const int delta : { 1, -1 }) {
        const int r = row + delta;
        if (r < 0 || r >= photos.size()) continue;
        m_images->requestPreview(photos.at(r));
    }
}

QString AppController::previewUrl(const QString &photoId) const
{
    if (photoId.isEmpty() || !m_previewKeys.contains(photoId)) return {};
    // 当前照片就绪后只刷新一次，其他缩略图完成不改变此 URL。
    return QStringLiteral("image://pixora/%1?t=%2").arg(photoId).arg(m_previewKeys.value(photoId));
}

QQuickImageProvider *AppController::previewProvider()
{
    // 引擎接管所有权；provider 只读 ImageCache，生命周期由引擎管理
    return new PreviewImageProvider(m_images);
}

QString AppController::thumbnailUrl(const QString &photoId) const
{
    const auto key = m_thumbKeys.value(photoId);
    if (!key) return {};
    return QStringLiteral("image://pixora/thumb/%1?t=%2").arg(photoId).arg(key);
}

QString AppController::imageUrl(const QString &path) const
{
    if (path.isEmpty() || !QFile::exists(path)) return QString();
    return QUrl::fromLocalFile(path).toString();
}

QVariantMap AppController::exif(const QString &photoId) const
{
    PhotoRepository repo;
    const PhotoRecord p = repo.findById(photoId);
    if (p.id.isEmpty()) return QVariantMap();
    return ExifReader::read(p.path).toJson().toVariantMap();
}

QVariantMap AppController::fileInfo(const QString &photoId) const
{
    PhotoRepository repo;
    const PhotoRecord p = repo.findById(photoId);
    if (p.id.isEmpty()) return QVariantMap();

    QVariantMap out;
    const QFileInfo fi(p.path);
    if (fi.exists()) {
        out.insert(QStringLiteral("birthTime"),
                   fi.birthTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        out.insert(QStringLiteral("accessed"),
                   fi.lastRead().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        out.insert(QStringLiteral("modified"),
                   fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        out.insert(QStringLiteral("folder"), fi.absolutePath());
        out.insert(QStringLiteral("suffix"), fi.suffix().toUpper());
        // 人类可读权限串（如 rw-r--r--），比数字更好懂
        QString perms;
        const QFile::Permissions pm = fi.permissions();
        const auto bit = [&perms, pm](QFile::Permission r, QFile::Permission w, QFile::Permission x,
                                      char rc, char wc, char xc) {
            perms += (pm & r) ? rc : '-';
            perms += (pm & w) ? wc : '-';
            perms += (pm & x) ? xc : '-';
        };
        bit(QFile::ReadOwner, QFile::WriteOwner, QFile::ExeOwner, 'r', 'w', 'x');
        bit(QFile::ReadGroup, QFile::WriteGroup, QFile::ExeGroup, 'r', 'w', 'x');
        bit(QFile::ReadOther, QFile::WriteOther, QFile::ExeOther, 'r', 'w', 'x');
        out.insert(QStringLiteral("permissions"), perms);
        out.insert(QStringLiteral("readable"), fi.isReadable());
    }
    out.insert(QStringLiteral("isRaw"), isRawFormat(p.format));
    out.insert(QStringLiteral("hasCompanion"), !p.companionPath.isEmpty());
    if (!p.captured.isNull())
        out.insert(QStringLiteral("captured"), p.captured.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    return out;
}

void AppController::revealInFileManager(const QString &path) const
{
    PlatformAdapter::instance().revealInFileManager(path);
}

QVector<PhotoRecord> AppController::selectedPhotos() const
{
    return m_filter->visiblePhotos(true);
}

QVariant AppController::previewOrganize(int rule, const QString &baseDir)
{
    const QVector<PhotoRecord> photos = selectedPhotos();
    const QJsonArray arr = m_organizer->preview(static_cast<OrganizeRule>(rule), photos, baseDir);
    const QVariant result = QJsonDocument(arr).toVariant();
    emit organizePreviewReady(result);
    return result;
}

bool AppController::organize(int rule, const QString &baseDir, bool move, int conflictPolicy)
{
    const QVector<PhotoRecord> photos = selectedPhotos();
    if (photos.isEmpty()) {
        setError(QStringLiteral("请先选择要整理的照片"));
        return false;
    }
    if (!flushEdits()) return false;
    const OrganizeReport report = m_organizer->execute(
        static_cast<OrganizeRule>(rule), photos, baseDir, move,
        static_cast<ConflictPolicy>(conflictPolicy),
        static_cast<PairFileTarget>(effectivePairTarget()));

    QVariantMap r;
    r.insert(QStringLiteral("succeeded"), report.succeeded);
    r.insert(QStringLiteral("failed"), report.failed);
    r.insert(QStringLiteral("skipped"), report.skipped);
    r.insert(QStringLiteral("renamed"), report.renamed);
    r.insert(QStringLiteral("failures"), QVariant::fromValue(report.failures));
    m_organizeReport = r;
    setStatus(QStringLiteral("整理完成：成功 %1，失败 %2，跳过 %3")
                  .arg(report.succeeded).arg(report.failed).arg(report.skipped));
    emit organizeFinished(r);
    refresh();
    return report.failed == 0;
}

bool AppController::organizeCustom(const QString &category, const QString &baseDir,
                                   bool move, int conflictPolicy)
{
    const QVector<PhotoRecord> photos = selectedPhotos();
    if (photos.isEmpty()) {
        setError(QStringLiteral("请先选择要整理的照片"));
        return false;
    }
    if (!flushEdits()) return false;
    const OrganizeReport report = m_organizer->organizeCustom(
        category, photos, baseDir, move, static_cast<ConflictPolicy>(conflictPolicy),
        static_cast<PairFileTarget>(effectivePairTarget()));
    QVariantMap r;
    r.insert(QStringLiteral("succeeded"), report.succeeded);
    r.insert(QStringLiteral("failed"), report.failed);
    r.insert(QStringLiteral("skipped"), report.skipped);
    r.insert(QStringLiteral("renamed"), report.renamed);
    r.insert(QStringLiteral("failures"), QVariant::fromValue(report.failures));
    m_organizeReport = r;
    emit organizeFinished(r);
    refresh();
    return report.failed == 0;
}

QVariant AppController::organizeHistory(int limit) const
{
    const QJsonArray arr = m_organizer->history(limit);
    return QJsonDocument(arr).toVariant();
}

QVariantMap AppController::organizeReport() const { return m_organizeReport; }

// ---------------------------------------------------------------------------
// 最近打开的文件夹（MRU，持久化）
// ---------------------------------------------------------------------------

namespace {
constexpr int kMaxRecentFolders = 10;
constexpr auto kRecentFoldersKey = "history/recentFolders";
}

void AppController::loadRecentFolders()
{
    QSettings settings;
    const QStringList stored = settings.value(QLatin1String(kRecentFoldersKey)).toStringList();
    m_recentFolders.clear();
    for (const QString &p : stored) {
        // 读取时过滤已被删除/卸载的目录，避免侧栏出现死条目
        if (p.isEmpty() || !QDir(p).exists()) continue;
        if (m_recentFolders.contains(p)) continue;
        m_recentFolders.append(p);
        if (m_recentFolders.size() >= kMaxRecentFolders) break;
    }
}

QStringList AppController::recentFolders() const { return m_recentFolders; }

void AppController::pushRecentFolder(const QString &folder)
{
    if (folder.isEmpty()) return;
    QStringList next = m_recentFolders;
    next.removeAll(folder);        // MRU：先摘掉旧位置
    next.prepend(folder);          // 再插到最前
    while (next.size() > kMaxRecentFolders) next.removeLast();
    if (next == m_recentFolders) return;
    m_recentFolders = next;
    QSettings settings;
    settings.setValue(QLatin1String(kRecentFoldersKey), m_recentFolders);
    emit recentFoldersChanged();
}

void AppController::removeRecentFolder(const QString &path)
{
    if (!m_recentFolders.contains(path)) return;
    m_recentFolders.removeAll(path);
    QSettings settings;
    settings.setValue(QLatin1String(kRecentFoldersKey), m_recentFolders);
    emit recentFoldersChanged();
}

void AppController::clearRecentFolders()
{
    if (m_recentFolders.isEmpty()) return;
    m_recentFolders.clear();
    QSettings settings;
    settings.setValue(QLatin1String(kRecentFoldersKey), m_recentFolders);
    emit recentFoldersChanged();
}

// ---------------------------------------------------------------------------
// 导出
// ---------------------------------------------------------------------------

QVector<PhotoRecord> AppController::exportScopePhotos(bool *fromSelection) const
{
    const bool hasSelection = m_library->selectedCount() > 0;
    if (fromSelection) *fromSelection = hasSelection;
    const auto visible = m_filter->visiblePhotos(hasSelection);
    // 预览和执行共用同一份实际文件列表，避免漏掉 RAW 或重复处理伴生文件。
    QVector<PhotoRecord> files;
    const int target = effectivePairTarget();
    for (const auto &photo : visible) {
        if (target != PairRawOnly) files.append(photo);
        if (target != PairJpegOnly && !photo.companionPath.isEmpty()) {
            PhotoRecord raw;
            raw.path = photo.companionPath;
            raw.fileName = QFileInfo(raw.path).fileName();
            raw.format = photo.companionFormat;
            files.append(raw);
        }
    }
    return files;
}

int AppController::exportCount() const
{
    return exportScopePhotos().size();
}

static QString exportFileName(const PhotoRecord &photo, int formatMode)
{
    const QFileInfo file(photo.path);
    if (formatMode == 1 && !formats::isRawSuffix(file.suffix()))
        return file.completeBaseName() + QStringLiteral(".jpg");
    return photo.fileName;
}

QVariantMap AppController::exportPreview(const QString &targetDir, int formatMode) const
{
    bool fromSelection = false;
    const QVector<PhotoRecord> photos = exportScopePhotos(&fromSelection);
    int conflicts = 0;
    int hasselbladCount = 0;
    int iccCount = 0;
    QStringList hasselbladFormats;
    if (!targetDir.trimmed().isEmpty()) {
        const QDir dir(targetDir);
        QSet<QString> names;
        for (const PhotoRecord &p : photos) {
            const QString name = exportFileName(p, formatMode);
            const bool sidecarConflict = !XmpMetadata::writesEmbedded(p.path)
                && (formatMode != 1 || formats::isRawSuffix(QFileInfo(p.path).suffix()))
                && QFile::exists(XmpMetadata::sidecarPath(p.path))
                && QFile::exists(XmpMetadata::sidecarPath(dir.filePath(name)));
            if (sidecarConflict || names.contains(name.toCaseFolded()) || QFile::exists(dir.filePath(name)))
                ++conflicts;
            names.insert(name.toCaseFolded());
        }
    }
    // 哈苏文件识别：只查本次导出范围内的文件头，不解码像素。
    // 提醒必须出现在导出弹窗里——用户最容易在这里把 TIFF-16 随手转成 sRGB JPEG。
    for (const PhotoRecord &p : photos) {
        const QString suffix = QFileInfo(p.path).suffix().toLower();
        // 3FR/FFF 按后缀即可确定；其余只读 TIFF/JPEG 的文件头找 Make/ICC，
        // 避免大批量导出时把每张 RAW 的前 512KB 都读一遍拖住 UI。
        const bool mayInspect = suffix == QStringLiteral("tif") || suffix == QStringLiteral("tiff")
                             || suffix == QStringLiteral("jpg") || suffix == QStringLiteral("jpeg");
        bool h = suffix == QStringLiteral("3fr") || suffix == QStringLiteral("fff")
              || (mayInspect && ColorProfile::isHasselblad(p.path));
        if (mayInspect) {
            const QByteArray icc = ColorProfile::embeddedIcc(p.path);
            if (!icc.isEmpty()) ++iccCount;
            if (!h && ColorProfile::iccDescription(icc)
                          .contains(QStringLiteral("hasselblad"), Qt::CaseInsensitive))
                h = true;
        }
        if (h) {
            ++hasselbladCount;
            if (!hasselbladFormats.contains(p.format)) hasselbladFormats << p.format;
        }
    }
    QVariantMap m;
    m.insert(QStringLiteral("count"), photos.size());
    m.insert(QStringLiteral("conflicts"), conflicts);
    m.insert(QStringLiteral("scope"), fromSelection ? QStringLiteral("selection")
                                                    : QStringLiteral("filter"));
    m.insert(QStringLiteral("scopeText"),
             fromSelection ? QStringLiteral("已选中的照片")
                           : QStringLiteral("当前筛选结果（未选中任何照片）"));
    m.insert(QStringLiteral("targetDir"), targetDir);
    m.insert(QStringLiteral("hasselbladCount"), hasselbladCount);
    m.insert(QStringLiteral("hasselbladFormats"), hasselbladFormats.join(QStringLiteral(" / ")));
    m.insert(QStringLiteral("iccCount"), iccCount);
    return m;
}

bool AppController::exportPhotos(const QString &targetDir, bool move, int conflictPolicy,
                                 int formatMode)
{
    if (targetDir.trimmed().isEmpty()) {
        setError(QStringLiteral("请先选择导出目标文件夹"));
        return false;
    }
    const QVector<PhotoRecord> photos = exportScopePhotos();
    if (photos.isEmpty()) {
        setError(QStringLiteral("没有可导出的照片（当前筛选结果为空）"));
        return false;
    }

    if (conflictPolicy < int(ConflictPolicy::Skip) || conflictPolicy > int(ConflictPolicy::Overwrite)
            || !QDir().mkpath(targetDir)) {
        setError(QStringLiteral("请检查导出目录和同名文件处理方式"));
        return false;
    }
    if (conflictPolicy == int(ConflictPolicy::Overwrite)) {
        QSet<QString> names;
        for (const auto &photo : photos) {
            const QString name = exportFileName(photo, formatMode);
            if (QFileInfo(photo.path).absoluteDir() == QDir(targetDir)
                    || QFileInfo(QDir(targetDir).filePath(name)).isSymLink()
                    || names.contains(name.toCaseFolded())) {
                setError(QStringLiteral("覆盖可能损坏原片或同批导出的文件，请改用自动重命名"));
                return false;
            }
            names.insert(name.toCaseFolded());
        }
    }
    if (!flushEdits()) return false;
    OrganizeReport report;
    QStringList failures;
    if (formatMode == 1) {
        // JPEG：重新编码并嵌入原始 ICC。只有位图源能安全转换；
        // RAW（含哈苏 3FR/FFF）一律原样复制，避免伪装成「已保留哈苏色」。
        for (const PhotoRecord &p : photos) {
            const QFileInfo fi(p.path);
            if (formats::isRawSuffix(fi.suffix())) {
                const FileOpResult copy = FileOperations().copy(
                    p.path, QDir(targetDir).filePath(p.fileName),
                    static_cast<ConflictPolicy>(conflictPolicy));
                if (copy.ok) {
                    if (copy.error == QStringLiteral("skipped:exists")) ++report.skipped;
                    else {
                        ++report.succeeded;
                        if (QFileInfo(copy.target).fileName() != p.fileName) ++report.renamed;
                    }
                    continue;
                }
                ++report.failed;
                failures << QStringLiteral("%1: %2").arg(p.fileName, copy.error);
                continue;
            }
            const QString requested = QDir(targetDir).filePath(exportFileName(p, formatMode));
            QString target = requested;
            if (QFile::exists(target)) {
                if (conflictPolicy == static_cast<int>(ConflictPolicy::Skip)) { ++report.skipped; continue; }
                if (conflictPolicy == static_cast<int>(ConflictPolicy::AutoRename))
                    target = FileOperations().uniquePath(target);
            }
            QByteArray jpeg;
            QString err;
            if (!ColorProfile::encodeJpeg(p.path, jpeg, 95, &err) || jpeg.isEmpty()) {
                ++report.failed;
                failures << QStringLiteral("%1: %2").arg(p.fileName, err);
                continue;
            }
            QSaveFile out(target);
            if (!out.open(QIODevice::WriteOnly) || out.write(jpeg) != jpeg.size() || !out.commit()) {
                ++report.failed;
                failures << QStringLiteral("%1: 写入 JPEG 失败").arg(p.fileName);
                continue;
            }
            ++report.succeeded;
            if (target != requested) ++report.renamed;
        }
        report.failures = failures;
    } else {
        // mode 0 / 2：原格式复制，保留字节级一致性（哈苏 16bit + ICC 完整）。
        // mode 2 的差异只在弹窗文案里提醒用户去 Phocus 做 RAW 转换。
        report = m_organizer->exportTo(
            targetDir, photos, move, static_cast<ConflictPolicy>(conflictPolicy),
            PairFileTarget::MainOnly);
    }

    QVariantMap r;
    r.insert(QStringLiteral("succeeded"), report.succeeded);
    r.insert(QStringLiteral("failed"), report.failed);
    r.insert(QStringLiteral("skipped"), report.skipped);
    r.insert(QStringLiteral("renamed"), report.renamed);
    r.insert(QStringLiteral("failures"), QVariant::fromValue(report.failures));
    m_organizeReport = r;
    setStatus(QStringLiteral("导出完成：成功 %1，失败 %2，跳过 %3")
                  .arg(report.succeeded).arg(report.failed).arg(report.skipped));
    emit organizeFinished(r);
    refresh();
    return report.failed == 0;
}

QString AppController::lastError() const { return m_lastError; }
void AppController::clearError() { m_lastError.clear(); }

} // namespace pixora
