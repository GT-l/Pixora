#include "AppController.h"
#include "Database.h"
#include "ExifReader.h"
#include "FileScanner.h"
#include "FilterModel.h"
#include "FolderTreeModel.h"
#include "ImageCache.h"
#include "Organizer.h"
#include "PhotoLibrary.h"
#include "PhotoRepository.h"
#include "PlatformAdapter.h"
#include "ReviewEngine.h"
#include "UpdateChecker.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>

namespace pixora {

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

    connect(m_scanner, &FileScanner::finished, this, &AppController::onScanFinished);
    connect(m_scanner, &FileScanner::cancelled, this, [this]() {
        m_scanning = false;
        emit scanningChanged();
    });
    connect(m_images, &ImageCache::imageReady, this, &AppController::onImageReady);
    connect(m_images, &ImageCache::imageFailed, this, [this](const QString &, const QString &error) {
        setStatus(error);
    });
    connect(m_library, &PhotoLibrary::errorOccurred, this, &AppController::setError);
    connect(m_updater, &UpdateChecker::errorOccurred, this, &AppController::setError);
    connect(m_review, &ReviewEngine::errorOccurred, this, &AppController::setError);
    connect(m_organizer, &Organizer::progress, this, [this](int done, int total) {
        setStatus(QStringLiteral("整理中 %1/%2").arg(done).arg(total));
    });

    setStatus(QStringLiteral("就绪 · 请打开照片文件夹"));
}

AppController::~AppController() = default;

QString AppController::appName() const { return QStringLiteral("Pixora"); }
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
QString AppController::status() const { return m_status; }
QString AppController::modifier() const { return PlatformAdapter::instance().keyModifierName(); }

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
    if (path.isEmpty() || !QDir(path).exists()) {
        setError(QStringLiteral("文件夹不存在：%1").arg(path));
        return false;
    }
    m_currentFolder = QDir::cleanPath(path);
    emit currentFolderChanged();

    m_folderTree->setRoot(m_currentFolder);
    m_folderTree->refreshCounts();

    m_scanning = true;
    m_scanProgress = 0;
    emit scanningChanged();
    emit scanProgressChanged();
    setStatus(QStringLiteral("正在扫描 %1 …").arg(m_currentFolder));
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

void AppController::onScanFinished(const QVector<PhotoRecord> &photos, const pixora::Error &error)
{
    m_scanning = false;
    emit scanningChanged();

    if (error) {
        setError(error.message());
        setStatus(QStringLiteral("扫描失败"));
        return;
    }

    // 保留已有的评级/标签/审阅状态：扫描结果以数据库记录为准补齐
    PhotoRepository repo;
    QVector<PhotoRecord> merged;
    merged.reserve(photos.size());
    for (PhotoRecord p : photos) {
        const PhotoRecord existing = repo.findById(p.id);
        if (!existing.id.isEmpty()) {
            p.rating = existing.rating;
            p.colorLabel = existing.colorLabel;
            p.reviewState = existing.reviewState;
        }
        merged.push_back(p);
    }
    repo.upsertBatch(merged);
    m_library->setPhotos(merged);
    m_scanProgress = merged.size();
    emit scanProgressChanged();
    setStatus(QStringLiteral("已加载 %1 张照片 · %2").arg(merged.size()).arg(m_currentFolder));
    seedThumbnailsFromCache();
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
    Q_UNUSED(photoId)
    Q_UNUSED(image)
    Q_UNUSED(highRes)
    // QML 侧 Image 元素直接从缓存文件加载；信号用于触发界面刷新
    emit thumbnailsReady();
}

bool AppController::enterReview(const QStringList &photoIds)
{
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
    if (!m_review->resume()) return false;
    emit reviewRequested();
    return true;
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
    const PhotoRecord p = repo.findById(photoId);
    if (!p.id.isEmpty()) m_images->requestPreview(p);
}

QString AppController::thumbnailUrl(const QString &photoId) const
{
    const QString path = m_images->thumbnailPath(photoId);
    if (path.isEmpty() || !QFile::exists(path)) return QString();
    return QUrl::fromLocalFile(path).toString();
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

void AppController::revealInFileManager(const QString &path) const
{
    PlatformAdapter::instance().revealInFileManager(path);
}

QVector<PhotoRecord> AppController::selectedPhotos() const
{
    PhotoRepository repo;
    QVector<PhotoRecord> result;
    const QStringList ids = m_library->selectedIds();
    for (const QString &id : ids) {
        PhotoRecord p = repo.findById(id);
        if (!p.id.isEmpty()) result.push_back(p);
    }
    return result;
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
    const OrganizeReport report = m_organizer->execute(
        static_cast<OrganizeRule>(rule), photos, baseDir, move,
        static_cast<ConflictPolicy>(conflictPolicy));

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
    const OrganizeReport report = m_organizer->organizeCustom(
        category, photos, baseDir, move, static_cast<ConflictPolicy>(conflictPolicy));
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
QString AppController::lastError() const { return m_lastError; }
void AppController::clearError() { m_lastError.clear(); }

} // namespace pixora
