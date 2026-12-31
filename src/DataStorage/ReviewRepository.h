#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QHash>

namespace pixora {

// 审阅会话 Repository：保存/恢复队列、每张照片的审阅状态和进度。
class ReviewRepository
{
public:
    int createSession(const QVector<PhotoRecord> &photos, const QString &sourceFolder, int currentIndex) const;
    Error saveQueue(int sessionId, const QVector<PhotoRecord> &photos) const;
    Error updateItemState(int sessionId, const QString &photoId, ReviewState state, int cursor = -1) const;
    Error updateProgress(int sessionId, int currentIndex) const;
    Error finishSession(int sessionId) const;

    ReviewSession activeSession(QVector<PhotoRecord> *photos = nullptr,
                                QHash<QString, ReviewState> *states = nullptr) const;
    ReviewSession session(int id) const;
    QVector<PhotoRecord> sessionPhotos(int sessionId) const;
    QHash<QString, ReviewState> sessionStates(int sessionId) const;
    int sessionCount() const;

    // 应用审阅结果到 photos 表（评级/标签按用户选择另行处理）
    Error applyReviewResultToPhotos(int sessionId) const;
};

} // namespace pixora
