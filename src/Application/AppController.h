#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QFutureWatcher>
#include <QObject>
#include <QVariant>
#include <QVector>

namespace pixora {

class FileScanner;
class FolderTreeModel;
class PhotoLibrary;
class FilterModel;
class ReviewEngine;
class Organizer;
class ImageCache;
class UpdateChecker;

// 应用层控制器：唯一暴露给 QML 的 C++ 门面。
// QML 只调用这里的 Q_INVOKABLE 方法并绑定属性，不直接访问文件、数据库或业务状态。
class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(QString currentFolder READ currentFolder NOTIFY currentFolderChanged)
    Q_PROPERTY(QObject *folders READ folders CONSTANT)
    Q_PROPERTY(QObject *photos READ photos CONSTANT)
    Q_PROPERTY(QObject *filtered READ filtered CONSTANT)
    Q_PROPERTY(QObject *review READ review CONSTANT)
    Q_PROPERTY(QObject *updater READ updater CONSTANT)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(int scanProgress READ scanProgress NOTIFY scanProgressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString modifier READ modifier CONSTANT)

public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    QString appName() const;
    QString appVersion() const;
    QString platform() const;
    QString currentFolder() const;
    QObject *folders() const;
    QObject *photos() const;
    QObject *filtered() const;
    QObject *review() const;
    QObject *updater() const;
    bool scanning() const;
    int scanProgress() const;
    QString status() const;
    QString modifier() const;

    Q_INVOKABLE bool openFolder(const QString &path);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void navigateFolder(const QString &path);
    Q_INVOKABLE bool enterReview(const QStringList &photoIds);
    Q_INVOKABLE bool enterReviewAll();
    Q_INVOKABLE bool resumeReview();
    Q_INVOKABLE void requestThumbnail(const QString &photoId, int size);
    Q_INVOKABLE void requestPreview(const QString &photoId);
    Q_INVOKABLE QString thumbnailUrl(const QString &photoId) const;
    Q_INVOKABLE QString imageUrl(const QString &path) const;
    Q_INVOKABLE QVariantMap exif(const QString &photoId) const;
    Q_INVOKABLE void revealInFileManager(const QString &path) const;

    Q_INVOKABLE bool organize(int rule, const QString &baseDir, bool move, int conflictPolicy);
    Q_INVOKABLE bool organizeCustom(const QString &category, const QString &baseDir,
                                    bool move, int conflictPolicy);
    Q_INVOKABLE QVariant previewOrganize(int rule, const QString &baseDir);
    Q_INVOKABLE QVariant organizeHistory(int limit) const;

    Q_INVOKABLE QVariantMap organizeReport() const;
    Q_INVOKABLE QString lastError() const;
    Q_INVOKABLE void clearError();

signals:
    void currentFolderChanged();
    void scanningChanged();
    void scanProgressChanged();
    void statusChanged();
    void errorOccurred(const QString &message);
    void thumbnailsReady();
    void reviewRequested();
    void organizeFinished(const QVariantMap &report);
    void organizePreviewReady(const QVariant &preview);

private slots:
    void onScanFinished(const QVector<PhotoRecord> &photos, const pixora::Error &error);
    void onImageReady(const QString &photoId, const QImage &image, bool highRes);
    void seedThumbnailsFromCache();

private:
    void setStatus(const QString &status);
    void setError(const QString &message);
    QVector<PhotoRecord> selectedPhotos() const;

    FileScanner *m_scanner = nullptr;
    FolderTreeModel *m_folderTree = nullptr;
    PhotoLibrary *m_library = nullptr;
    FilterModel *m_filter = nullptr;
    ReviewEngine *m_review = nullptr;
    Organizer *m_organizer = nullptr;
    ImageCache *m_images = nullptr;
    UpdateChecker *m_updater = nullptr;

    QString m_currentFolder;
    QString m_status;
    QString m_lastError;
    bool m_scanning = false;
    int m_scanProgress = 0;
    QVariantMap m_organizeReport;
};

} // namespace pixora
