#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QString>
#include <QVector>

namespace pixora {

// 无数据库元数据存储。
//
// 照片的星级 / 颜色标签 / 审阅状态以文件 XMP 为唯一权威来源（见 XmpMetadata），
// 本类只维护「路径 ↔ id」的内存索引，并把审阅会话与操作历史存成 AppData 下的 JSON。
//
// 旧 pixora.sqlite3 只在初始化时做一次性只读迁移，迁移成功后删除旧库及 WAL/SHM
// 与更新半成品，之后程序不再依赖任何数据库。
class MetadataStore
{
public:
    static MetadataStore &instance();

    // dataDir：JSON 状态目录；legacyDb：旧数据库路径（可为空）
    Error initialize(const QString &dataDir, const QString &legacyDb = QString());
    bool isReady() const;
    QString dataDir() const;

    // 扫描结果注册：读取每份文件的 XMP，补齐评级/标签/审阅状态
    void registerPhotos(const QVector<PhotoRecord> &photos);
    void upsert(const PhotoRecord &photo);
    PhotoRecord findById(const QString &id) const;
    PhotoRecord findByPath(const QString &path) const;
    QVector<PhotoRecord> all() const;
    QVector<PhotoRecord> byFolder(const QString &folderPath) const;
    QStringList folders() const;
    int count() const;
    void removeMissing(const QStringList &existingPaths);

    Error setRating(const QString &id, int rating);
    Error setColorLabel(const QString &id, ColorLabel label);
    Error setReviewState(const QString &id, ReviewState state);
    Error setPixelSize(const QString &id, int width, int height);   // 内存态
    Error setExifJson(const QString &id, const QString &json);      // 内存态

    // 审阅会话（JSON）
    int createSession(const QVector<PhotoRecord> &photos, const QString &sourceFolder, int currentIndex);
    Error saveQueue(int sessionId, const QVector<PhotoRecord> &photos);
    Error updateItemState(int sessionId, const QString &photoId, ReviewState state, int cursor = -1);
    Error updateProgress(int sessionId, int currentIndex);
    Error finishSession(int sessionId);
    ReviewSession activeSession(QVector<PhotoRecord> *photos = nullptr,
                                QHash<QString, ReviewState> *states = nullptr) const;
    ReviewSession session(int id) const;
    QVector<PhotoRecord> sessionPhotos(int sessionId) const;
    QHash<QString, ReviewState> sessionStates(int sessionId) const;
    int sessionCount() const;
    Error applyReviewResultToPhotos(int sessionId);

    // 操作历史（JSON）
    Error logOperation(const QString &kind, const QString &source, const QString &target,
                       bool success, const QString &error);
    QVector<QJsonObject> recentOperations(int limit) const;
    int operationCount() const;

    // 迁移与清理（供启动时与测试调用）
    static Error migrateLegacyAndCleanup(const QString &legacyDb, const QString &dataDir);

private:
    MetadataStore() = default;
    Q_DISABLE_COPY(MetadataStore)

    QByteArray readJsonFile(const QString &name) const;
    Error writeJsonFile(const QString &name, const QByteArray &bytes) const;
    QJsonObject loadState() const;
    Error saveState(const QJsonObject &state) const;
    QJsonArray loadHistory() const;
    Error saveHistory(const QJsonArray &history) const;
    PhotoRecord recordFromJson(const QJsonObject &o) const;

    // 只缓存正在操作的会话。位置与状态按队列快照序号关联，避免每次切图解析所有照片。
    struct Progress {
        int id = 0;
        int cursor = 0;
        QString revision;
        QByteArray states;
        QMultiHash<QString, int> rows;
    };
    void indexProgress(const QJsonObject &session);
    bool prepareProgress(int id);
    Error saveProgress() const;
    Progress m_progress;
    mutable QMutex m_mutex;
    QHash<QString, PhotoRecord> m_records;
    QString m_dataDir;
    bool m_ready = false;
};

} // namespace pixora
