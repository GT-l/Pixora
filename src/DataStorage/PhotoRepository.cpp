#include "PhotoRepository.h"
#include "Database.h"

#include <QDir>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QLatin1String>

namespace pixora {
namespace {

QString nowIso() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); }

QString normalizeFolder(const QString &path)
{
    return QDir::cleanPath(path);
}

PhotoRecord recordFromQuery(QSqlQuery &q)
{
    PhotoRecord p;
    p.id = q.value(QStringLiteral("id")).toString();
    p.path = q.value(QStringLiteral("path")).toString();
    p.fileName = q.value(QStringLiteral("file_name")).toString();
    p.format = q.value(QStringLiteral("format")).toString();
    p.fileSize = q.value(QStringLiteral("file_size")).toLongLong();
    p.width = q.value(QStringLiteral("width")).toInt();
    p.height = q.value(QStringLiteral("height")).toInt();
    p.modified = QDateTime::fromString(q.value(QStringLiteral("modified")).toString(), Qt::ISODateWithMs);
    p.captured = QDateTime::fromString(q.value(QStringLiteral("captured")).toString(), Qt::ISODateWithMs);
    p.rating = q.value(QStringLiteral("rating")).toInt();
    p.colorLabel = static_cast<ColorLabel>(q.value(QStringLiteral("color_label")).toInt());
    p.reviewState = static_cast<ReviewState>(q.value(QStringLiteral("review_state")).toInt());
    return p;
}

} // namespace

constexpr auto kSelectColumns =
    "id, path, file_name, format, file_size, width, height, modified, captured, rating, color_label, review_state";

Error PhotoRepository::upsert(const PhotoRecord &photo) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "INSERT INTO photos (id, path, file_name, format, file_size, width, height, modified, captured, "
        "rating, color_label, review_state, exif_json, updated_at) "
        "VALUES (:id, :path, :name, :format, :size, :w, :h, :modified, :captured, :rating, :color, :state, :exif, :now) "
        "ON CONFLICT(id) DO UPDATE SET "
        "path=excluded.path, file_name=excluded.file_name, format=excluded.format, file_size=excluded.file_size, "
        "width=excluded.width, height=excluded.height, modified=excluded.modified, captured=excluded.captured, "
        "updated_at=excluded.updated_at"));
    q.bindValue(QStringLiteral(":id"), photo.id);
    q.bindValue(QStringLiteral(":path"), photo.path);
    q.bindValue(QStringLiteral(":name"), photo.fileName);
    q.bindValue(QStringLiteral(":format"), photo.format);
    q.bindValue(QStringLiteral(":size"), photo.fileSize);
    q.bindValue(QStringLiteral(":w"), photo.width);
    q.bindValue(QStringLiteral(":h"), photo.height);
    q.bindValue(QStringLiteral(":modified"), photo.modified.toString(Qt::ISODateWithMs));
    q.bindValue(QStringLiteral(":captured"), photo.captured.toString(Qt::ISODateWithMs));
    q.bindValue(QStringLiteral(":rating"), photo.rating);
    q.bindValue(QStringLiteral(":color"), static_cast<int>(photo.colorLabel));
    q.bindValue(QStringLiteral(":state"), static_cast<int>(photo.reviewState));
    q.bindValue(QStringLiteral(":exif"), QString());
    q.bindValue(QStringLiteral(":now"), nowIso());
    if (!q.exec())
        return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::upsertBatch(const QVector<PhotoRecord> &photos) const
{
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    for (const PhotoRecord &p : photos) {
        Error e = upsert(p);
        if (e) { db.rollback(); return e; }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

PhotoRecord PhotoRepository::findById(const QString &id) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("SELECT %1 FROM photos WHERE id = :id").arg(QLatin1String(kSelectColumns)));
    q.bindValue(QStringLiteral(":id"), id);
    PhotoRecord p;
    if (q.exec() && q.next()) p = recordFromQuery(q);
    return p;
}

PhotoRecord PhotoRepository::findByPath(const QString &path) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("SELECT %1 FROM photos WHERE path = :path").arg(QLatin1String(kSelectColumns)));
    q.bindValue(QStringLiteral(":path"), path);
    PhotoRecord p;
    if (q.exec() && q.next()) p = recordFromQuery(q);
    return p;
}

QVector<PhotoRecord> PhotoRepository::all() const
{
    QVector<PhotoRecord> result;
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral("SELECT %1 FROM photos ORDER BY file_name").arg(QLatin1String(kSelectColumns)))) {
        while (q.next()) result.push_back(recordFromQuery(q));
    }
    return result;
}

QVector<PhotoRecord> PhotoRepository::byFolder(const QString &folderPath) const
{
    QVector<PhotoRecord> result;
    const QString prefix = normalizeFolder(folderPath) + QLatin1Char('/');
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("SELECT %1 FROM photos WHERE path LIKE :prefix ORDER BY file_name").arg(QLatin1String(kSelectColumns)));
    q.bindValue(QStringLiteral(":prefix"), prefix + QStringLiteral("%"));
    if (q.exec()) {
        while (q.next()) result.push_back(recordFromQuery(q));
    }
    return result;
}

QStringList PhotoRepository::folders() const
{
    QStringList result;
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral("SELECT DISTINCT path FROM photos"))) {
        while (q.next()) {
            const QFileInfo fi(q.value(0).toString());
            const QString dir = fi.absolutePath();
            if (!result.contains(dir)) result.push_back(dir);
        }
    }
    result.sort();
    return result;
}

Error PhotoRepository::setRating(const QString &id, int rating) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE photos SET rating = :r, updated_at = :now WHERE id = :id"));
    q.bindValue(QStringLiteral(":r"), qBound(0, rating, 5));
    q.bindValue(QStringLiteral(":now"), nowIso());
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setRatingBatch(const QStringList &ids, int rating) const
{
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    for (const QString &id : ids) {
        Error e = setRating(id, rating);
        if (e) { db.rollback(); return e; }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setColorLabel(const QString &id, ColorLabel label) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE photos SET color_label = :c, updated_at = :now WHERE id = :id"));
    q.bindValue(QStringLiteral(":c"), static_cast<int>(label));
    q.bindValue(QStringLiteral(":now"), nowIso());
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setColorLabelBatch(const QStringList &ids, ColorLabel label) const
{
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    for (const QString &id : ids) {
        Error e = setColorLabel(id, label);
        if (e) { db.rollback(); return e; }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setReviewState(const QString &id, ReviewState state) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE photos SET review_state = :s, updated_at = :now WHERE id = :id"));
    q.bindValue(QStringLiteral(":s"), static_cast<int>(state));
    q.bindValue(QStringLiteral(":now"), nowIso());
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setPixelSize(const QString &id, int width, int height) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE photos SET width = :w, height = :h, updated_at = :now "
                             "WHERE id = :id"));
    q.bindValue(QStringLiteral(":w"), width);
    q.bindValue(QStringLiteral(":h"), height);
    q.bindValue(QStringLiteral(":now"), nowIso());
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::setExifJson(const QString &id, const QString &json) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE photos SET exif_json = :j WHERE id = :id"));
    q.bindValue(QStringLiteral(":j"), json);
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error PhotoRepository::removeMissing(const QStringList &existingPaths) const
{
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    const QSet<QString> keep(existingPaths.begin(), existingPaths.end());
    const auto records = all();
    for (const PhotoRecord &p : records) {
        if (!keep.contains(p.path)) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral("DELETE FROM photos WHERE id = :id"));
            q.bindValue(QStringLiteral(":id"), p.id);
            q.exec();
        }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

int PhotoRepository::count() const
{
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM photos")) && q.next())
        return q.value(0).toInt();
    return 0;
}

} // namespace pixora
