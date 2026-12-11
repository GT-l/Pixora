#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QStringList>

namespace pixora {

// 照片元数据入口（v1.6 起底层为文件 XMP + 内存索引，不再有数据库）。
// 类名保持不变，避免大范围改动既有调用点。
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
    // 协同处理：按路径直接写伴生文件（如 RAW sidecar）星级，不影响主文件记录
    Error setRatingForPath(const QString &path, int rating) const;
    Error setRatingBatch(const QStringList &ids, int rating) const;
    Error setColorLabel(const QString &id, ColorLabel label) const;
    Error setColorLabelBatch(const QStringList &ids, ColorLabel label) const;
    Error setReviewState(const QString &id, ReviewState state) const;
    Error setPixelSize(const QString &id, int width, int height) const;
    Error setExifJson(const QString &id, const QString &json) const;

    Error removeMissing(const QStringList &existingPaths) const;
    int count() const;
};

} // namespace pixora
