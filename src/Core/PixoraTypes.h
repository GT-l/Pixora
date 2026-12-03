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

// 单张照片的元数据。原始文件永不修改；评级/标签/审阅状态存于 SQLite。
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

} // namespace pixora

Q_DECLARE_METATYPE(pixora::PhotoRecord)
Q_DECLARE_METATYPE(pixora::ReviewState)
Q_DECLARE_METATYPE(pixora::ColorLabel)
Q_DECLARE_METATYPE(pixora::ReviewSession)
Q_DECLARE_METATYPE(QVector<pixora::PhotoRecord>)
