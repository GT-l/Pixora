#include "PhotoRepository.h"
#include "MetadataStore.h"
#include "XmpMetadata.h"

namespace pixora {

Error PhotoRepository::upsert(const PhotoRecord &photo) const
{
    MetadataStore::instance().upsert(photo);
    return Error::ok();
}

Error PhotoRepository::upsertBatch(const QVector<PhotoRecord> &photos) const
{
    MetadataStore::instance().registerPhotos(photos);
    return Error::ok();
}

PhotoRecord PhotoRepository::findById(const QString &id) const
{
    return MetadataStore::instance().findById(id);
}

PhotoRecord PhotoRepository::findByPath(const QString &path) const
{
    return MetadataStore::instance().findByPath(path);
}

QVector<PhotoRecord> PhotoRepository::all() const
{
    return MetadataStore::instance().all();
}

QVector<PhotoRecord> PhotoRepository::byFolder(const QString &folderPath) const
{
    return MetadataStore::instance().byFolder(folderPath);
}

QStringList PhotoRepository::folders() const
{
    return MetadataStore::instance().folders();
}

Error PhotoRepository::setRating(const QString &id, int rating) const
{
    return MetadataStore::instance().setRating(id, rating);
}

Error PhotoRepository::setRatingForPath(const QString &path, int rating) const
{
    if (path.isEmpty()) return Error::io(QStringLiteral("伴生文件路径为空"));
    // 保留该文件的颜色标签/审阅状态，只改 xmp:Rating（RAW 走 sidecar）。
    const XmpMetadata::Meta meta = XmpMetadata::read(path);
    return XmpMetadata::write(path, qBound(0, rating, 5), meta.color, meta.state);
}

Error PhotoRepository::setRatingBatch(const QStringList &ids, int rating) const
{
    for (const QString &id : ids) {
        const Error e = setRating(id, rating);
        if (e) return e;
    }
    return Error::ok();
}

Error PhotoRepository::setColorLabel(const QString &id, ColorLabel label) const
{
    return MetadataStore::instance().setColorLabel(id, label);
}

Error PhotoRepository::setColorLabelBatch(const QStringList &ids, ColorLabel label) const
{
    for (const QString &id : ids) {
        const Error e = setColorLabel(id, label);
        if (e) return e;
    }
    return Error::ok();
}

Error PhotoRepository::setReviewState(const QString &id, ReviewState state) const
{
    return MetadataStore::instance().setReviewState(id, state);
}

Error PhotoRepository::setPixelSize(const QString &id, int width, int height) const
{
    return MetadataStore::instance().setPixelSize(id, width, height);
}

Error PhotoRepository::setExifJson(const QString &id, const QString &json) const
{
    return MetadataStore::instance().setExifJson(id, json);
}

Error PhotoRepository::removeMissing(const QStringList &existingPaths) const
{
    MetadataStore::instance().removeMissing(existingPaths);
    return Error::ok();
}

int PhotoRepository::count() const
{
    return MetadataStore::instance().count();
}

} // namespace pixora
