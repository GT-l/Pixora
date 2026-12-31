#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QFutureWatcher>
#include <QObject>
#include <QHash>

class QQuickImageProvider;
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
    // 审阅到最后一张时的行为：0 = 在文件中循环，1 = 切换到下一个文件夹
    Q_PROPERTY(int reviewEndAction READ reviewEndAction WRITE setReviewEndAction
                   NOTIFY reviewEndActionChanged)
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
    Q_PROPERTY(int thumbnailVersion READ thumbnailVersion NOTIFY thumbnailsReady)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString modifier READ modifier CONSTANT)
    // 协同处理：同名 JPG+RAW 视为同一张（复制/移动同步、预览只显示一张）
    Q_PROPERTY(bool pairProcessing READ pairProcessing WRITE setPairProcessing
                   NOTIFY pairProcessingChanged)
    // 协同处理的文件范围：0=主文件+伴生（一起），1=仅主文件 JPG，2=仅伴生 RAW。
    // 同时作用于星标写入、导出与整理；QSettings photos/pairTarget 持久化。
    Q_PROPERTY(int pairTarget READ pairTarget WRITE setPairTarget NOTIFY pairTargetChanged)
    // 审阅模式快捷键提示：用户点过「不再提醒」后持久化，下次不再显示
    Q_PROPERTY(bool reviewHintsDismissed READ reviewHintsDismissed
                   WRITE setReviewHintsDismissed NOTIFY reviewHintsDismissedChanged)
    // 审阅标记方式（可多选）：rightClick / numberPad / bottomBar。
    // 位标志存 QSettings，0 视为缺省（右键 + 数字键盘），底部工作台默认关闭。
    Q_PROPERTY(QStringList reviewMarkMethods READ reviewMarkMethods
                   WRITE setReviewMarkMethods NOTIFY reviewMarkMethodsChanged)
    // 缩略图/预览解码队列中剩余任务数（加载进度条）
    Q_PROPERTY(int pendingImageTasks READ pendingImageTasks NOTIFY pendingImageTasksChanged)
    // 最近打开的文件夹（MRU，最多 10 条，持久化在 QSettings）
    Q_PROPERTY(QStringList recentFolders READ recentFolders NOTIFY recentFoldersChanged)
    // 用户可选主题色（QSettings ui/accent 持久化，所有 PixoraTheme 实例共同绑定）
    Q_PROPERTY(QString themeAccent READ themeAccent WRITE setThemeAccent NOTIFY themeAccentChanged)

public:
    // 审阅到末尾后的动作
    enum ReviewEndAction {
        ReviewLoop = 0,       // 在文件中循环
        ReviewNextFolder = 1  // 切换到下一个文件夹
    };
    Q_ENUM(ReviewEndAction)

    // 协同处理目标范围（与 PixoraTypes::PairFileTarget 数值一致，供 QML 使用）
    enum PairTarget { PairBoth = 0, PairJpegOnly = 1, PairRawOnly = 2 };
    Q_ENUM(PairTarget)

    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    QString appName() const;
    QString themeAccent() const;
    void setThemeAccent(const QString &color);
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
    int thumbnailVersion() const;
    QString status() const;
    QString modifier() const;
    int reviewEndAction() const;
    void setReviewEndAction(int action);
    bool pairProcessing() const;
    void setPairProcessing(bool enabled);
    int pairTarget() const;
    void setPairTarget(int target);
    bool reviewHintsDismissed() const;
    Q_INVOKABLE void setReviewHintsDismissed(bool dismissed);
    QStringList reviewMarkMethods() const;
    void setReviewMarkMethods(const QStringList &methods);
    Q_INVOKABLE bool reviewMarkMethodEnabled(const QString &method) const;
    Q_INVOKABLE void toggleReviewMarkMethod(const QString &method);
    int pendingImageTasks() const;
    QStringList recentFolders() const;

    // 最近打开记录
    Q_INVOKABLE void clearRecentFolders();
    Q_INVOKABLE void removeRecentFolder(const QString &path);

    // 审阅界面内改星级/颜色：同步审阅队列徽标与主界面网格
    Q_INVOKABLE void reviewSetRating(int rating);
    Q_INVOKABLE void reviewSetColor(int color);

    Q_INVOKABLE bool openFolder(const QString &path);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void navigateFolder(const QString &path);

    // 文件夹浏览 / 导入（供自定义选择器与拖拽导入使用）
    Q_INVOKABLE QVariantList places() const;
    Q_INVOKABLE QVariantList folderEntries(const QString &path) const;
    Q_INVOKABLE QString parentPath(const QString &path) const;
    Q_INVOKABLE QString homePath() const;
    Q_INVOKABLE QString expandPath(const QString &path) const;
    Q_INVOKABLE bool pathIsDir(const QString &path) const;
    Q_INVOKABLE int photoCountInFolder(const QString &path) const;
    Q_INVOKABLE bool importDroppedPaths(const QStringList &paths);

    Q_INVOKABLE bool enterReview(const QStringList &photoIds);
    Q_INVOKABLE bool enterReviewAll();
    Q_INVOKABLE bool resumeReview();
    // 审阅模式导航：到达末尾时按设置循环，或切换到下一个包含照片的文件夹
    Q_INVOKABLE void reviewNext();
    Q_INVOKABLE void reviewPrevious();
    Q_INVOKABLE void reviewKeep();
    Q_INVOKABLE bool confirmReview();
    Q_INVOKABLE void requestThumbnail(const QString &photoId, int size);
    Q_INVOKABLE void requestPreview(const QString &photoId);
    Q_INVOKABLE QString thumbnailUrl(const QString &photoId) const;
    Q_INVOKABLE QString imageUrl(const QString &path) const;
    // 预览大图 URL：走 image provider，已按 EXIF 方向矫正且限幅解码
    Q_INVOKABLE QString previewUrl(const QString &photoId) const;
    // 供 main.cpp 注册 image provider（引擎接管所有权）
    QQuickImageProvider *previewProvider();
    Q_INVOKABLE QVariantMap exif(const QString &photoId) const;
    // 文件级详细信息（创建/访问时间、所在目录、扩展名、是否 RAW 等）。
    // EXIF 只覆盖拍摄参数，文件系统层面的信息必须单独给出，否则「详细信息」永远不完整。
    Q_INVOKABLE QVariantMap fileInfo(const QString &photoId) const;
    Q_INVOKABLE void revealInFileManager(const QString &path) const;

    Q_INVOKABLE bool organize(int rule, const QString &baseDir, bool move, int conflictPolicy);
    Q_INVOKABLE bool organizeCustom(const QString &category, const QString &baseDir,
                                    bool move, int conflictPolicy);
    Q_INVOKABLE QVariant previewOrganize(int rule, const QString &baseDir);
    Q_INVOKABLE QVariant organizeHistory(int limit) const;

    Q_INVOKABLE QVariantMap organizeReport() const;

    // ---- 导出 ----
    // 数据源优先级：已选中照片 → 当前筛选结果（全部可见照片）。
    // 旧版只有「分类整理」且只吃选中项，用户按星级筛选后没全选就只导出一档（v1.5.0）。
    Q_INVOKABLE int exportCount() const;
    // 返回 {count, conflicts, scope, scopeText, targetDir}
    Q_INVOKABLE QVariantMap exportPreview(const QString &targetDir, int formatMode = 0) const;
    // formatMode: 0 = 原格式（推荐，逐字节保留 ICC/位深），
    //            1 = JPEG（嵌入原 ICC，8bit 有损），
    //            2 = 其他 RAW/DNG（原样复制，提示用 Phocus 转换）。
    Q_INVOKABLE bool exportPhotos(const QString &targetDir, bool move, int conflictPolicy,
                                  int formatMode = 0);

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
    void reviewEndActionChanged();
    void pairProcessingChanged();
    void pairTargetChanged();
    void reviewHintsDismissedChanged();
    void reviewMarkMethodsChanged();
    void pendingImageTasksChanged(int pending);
    void organizeFinished(const QVariantMap &report);
    void organizePreviewReady(const QVariant &preview);
    void recentFoldersChanged();
    void themeAccentChanged();

private slots:
    void onScanFinished(const QVector<PhotoRecord> &photos, const pixora::Error &error);
    void onImageReady(const QString &photoId, const QImage &image, bool highRes);
    void seedThumbnailsFromCache();

private:
    bool flushEdits();
    int reviewEditRow();
    void setStatus(const QString &status);
    void setError(const QString &message);
    int effectivePairTarget() const { return m_pairProcessing ? m_pairTarget : PairBoth; }
    QVector<PhotoRecord> selectedPhotos() const;
    QVector<PhotoRecord> exportScopePhotos(bool *fromSelection = nullptr) const;
    void pushRecentFolder(const QString &folder);
    void loadRecentFolders();
    void applyPendingSelection();
    void advancePastReviewEnd();
    QString nextFolderWithPhotos(const QString &currentFolder) const;

    FileScanner *m_scanner = nullptr;
    FolderTreeModel *m_folderTree = nullptr;
    PhotoLibrary *m_library = nullptr;
    FilterModel *m_filter = nullptr;
    ReviewEngine *m_review = nullptr;
    Organizer *m_organizer = nullptr;
    ImageCache *m_images = nullptr;
    UpdateChecker *m_updater = nullptr;

    QString m_currentFolder;
    QStringList m_recentFolders;
    QStringList m_pendingSelection;
    QString m_status;
    QString m_lastError;
    QString m_themeAccent = QStringLiteral("#7AA2FF");
    bool m_pendingReviewAll = false;
    int m_reviewEndAction = ReviewLoop;
    bool m_pairProcessing = false;
    int m_pairTarget = 0;
    bool m_reviewHintsDismissed = false;
    QStringList m_reviewMarkMethods;
    bool m_scanning = false;
    int m_scanProgress = 0;
    int m_skippedEmptyFiles = 0;   // 本次扫描跳过的 0 字节空文件数量
    quint64 m_scanRevision = 0;
    bool m_scanOverlapsWrites = false;
    QHash<QString, qint64> m_thumbKeys;
    QHash<QString, qint64> m_previewKeys;
    bool m_refreshQueued = false;
    int m_thumbnailVersion = 0;
    QVariantMap m_organizeReport;
};

} // namespace pixora
