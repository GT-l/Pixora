#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QStringList>

namespace pixora {

// 照片元数据 Repository：所有评级/标签/审阅状态的持久化唯一入口。
class PhotoRepository
{
public:
    Error upsert(const PhotoRecord &photo) const;
    Error upsertBatch(const QVector<PhotoRecord> &photos) const;

    PhotoRecord findById(const QString &id) const;
    PhotoRecord findByPath(const QString &path) const;
    QVector<PhotoRecord> all() const;
    QVector<PhotoRecord> byFolder(const QString &folderPath) const;
    QStringList folders() const;

    Error setRating(const QString &id, int rating) const;
    Error setRatingBatch(const QStringList &ids, int rating) const;
    Error setColorLabel(const QString &id, ColorLabel label) const;
    Error setColorLabelBatch(const QStringList &ids, ColorLabel label) const;
    Error setReviewState(const QString &id, ReviewState state) const;
    // 尺寸回填：扫描阶段拿不到尺寸、但后续从文件头解析成功时写回，避免永久 0×0。
    Error setPixelSize(const QString &id, int width, int height) const;
    Error setExifJson(const QString &id, const QString &json) const;

    Error removeMissing(const QStringList &existingPaths) const;
    int count() const;
};

} // namespace pixora
