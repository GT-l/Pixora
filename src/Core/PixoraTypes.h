#pragma once

#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace pixora {

// ---------------------------------------------------------------------------
// 审阅状态：与星级、颜色标签完全独立的数据维度。
// C++ 是唯一状态来源，QML 不得维护第二套审阅状态。
// ---------------------------------------------------------------------------
enum class ReviewState : int {
    Pending = 0,   // 待审阅
    Kept = 1,      // 已保留
    Rejected = 2   // 已剔除（仅移出审阅队列，不删除原始文件）
};

enum class ColorLabel : int {
    None = 0,
    Red = 1,
    Orange = 2,
    Yellow = 3,
    Green = 4,
    Blue = 5,
    Purple = 6
};

enum class SortKey : int {
    FileName = 0,
    FileSize = 1,
    Modified = 2,
    Dimensions = 3,
    Rating = 4,
    Captured = 5
};

enum class ConflictPolicy : int {
    Skip = 0,          // 跳过同名文件
    AutoRename = 1,    // 自动重命名（默认）
    Overwrite = 2      // 覆盖（必须二次确认）
};

enum class OrganizeRule : int {
    ByRating = 0,
    ByColorLabel = 1,
    ByReviewResult = 2,
    Custom = 3
};

// 协同处理开启后，星标 / 导出 / 整理作用于成组文件中的哪些文件。
// 主文件默认是 JPG（配对时 RAW 被吸收为伴生），所以用 Main/Companion 命名，
// QML 侧按「一起 / 仅 JPG / 仅 RAW」展示。
enum class PairFileTarget : int {
    Both = 0,          // 主文件 + 伴生文件都处理（默认）
    MainOnly = 1,      // 只处理主文件（JPG）
    CompanionOnly = 2   // 只处理伴生文件（RAW）
};

// 单张照片的元数据。像素数据永不修改；评级/标签/审阅状态存于文件 XMP。
struct PhotoRecord {
    QString id;              // 稳定身份：绝对路径的规范化哈希（路径大小写/分隔符差异归一）
    QString path;            // 绝对路径
    QString fileName;
    QString format;          // JPEG/PNG/HEIC/TIFF/WEBP/DNG/CR2/...
    qint64 fileSize = 0;
    int width = 0;
    int height = 0;
    QDateTime modified;
    QDateTime captured;
    int rating = 0;          // 0~5
    ColorLabel colorLabel = ColorLabel::None;
    ReviewState reviewState = ReviewState::Pending;

    // 协同处理：同名 JPG+RAW 成组时的伴生文件（由扫描后配对逻辑填充）。
    // 显示记录（优先 JPEG）持有 RAW 伴生路径；复制/移动时伴生文件同步处理。
    QString companionPath;     // 伴生文件绝对路径（空 = 无伴生）
    QString companionFormat;   // 伴生文件格式（如 DNG/CR3）

    QJsonObject toJson() const;
    static PhotoRecord fromJson(const QJsonObject &obj);
};

// 审阅会话的持久化快照。
struct ReviewSession {
    int id = 0;
    QDateTime startedAt;
    QDateTime finishedAt;
    int currentIndex = 0;
    int total = 0;
    QString sourceFolder;
    bool finished = false;
};

// 文件操作结果（复制/移动/重命名/整理）。
struct FileOpResult {
    bool ok = false;
    QString source;
    QString target;
    QString error;
};

// 整理任务的执行结果统计。
struct OrganizeReport {
    int succeeded = 0;
    int failed = 0;
    int skipped = 0;
    int renamed = 0;
    QStringList failures;
};

QString colorLabelName(ColorLabel label);
QColor colorLabelColor(ColorLabel label);
QString reviewStateName(ReviewState state);
QString formatFileSize(qint64 bytes);

// 协同处理：把同名（同目录、忽略大小写）的 JPG 与 RAW 文件配成一组。
// JPEG 记录获得 companionPath/companionFormat；已配对的 RAW 记录从列表移除
//（预览只显示一张）。无 JPEG 伴生的 RAW 保持原样可见。
void applyPairing(QVector<PhotoRecord> &photos);

// 是否为 RAW 格式（用于 UI 角标与配对判定）
bool isRawFormat(const QString &format);

} // namespace pixora

Q_DECLARE_METATYPE(pixora::PhotoRecord)
Q_DECLARE_METATYPE(pixora::ReviewState)
Q_DECLARE_METATYPE(pixora::ColorLabel)
Q_DECLARE_METATYPE(pixora::ReviewSession)
Q_DECLARE_METATYPE(QVector<pixora::PhotoRecord>)
