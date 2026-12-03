#include "ReviewRepository.h"
#include "Database.h"
#include "PhotoRepository.h"

#include <QLatin1String>
#include <QSqlError>
#include <QSqlQuery>

namespace pixora {
namespace {
QString nowIso() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); }

constexpr auto kSelectPhotos =
    "p.id, p.path, p.file_name, p.format, p.file_size, p.width, p.height, p.modified, p.captured, "
    "p.rating, p.color_label, p.review_state";

PhotoRecord recordFromQuery(QSqlQuery &q)
{
    PhotoRecord p;
    p.id = q.value(0).toString();
    p.path = q.value(1).toString();
    p.fileName = q.value(2).toString();
    p.format = q.value(3).toString();
    p.fileSize = q.value(4).toLongLong();
    p.width = q.value(5).toInt();
    p.height = q.value(6).toInt();
    p.modified = QDateTime::fromString(q.value(7).toString(), Qt::ISODateWithMs);
    p.captured = QDateTime::fromString(q.value(8).toString(), Qt::ISODateWithMs);
    p.rating = q.value(9).toInt();
    p.colorLabel = static_cast<ColorLabel>(q.value(10).toInt());
    p.reviewState = static_cast<ReviewState>(q.value(11).toInt());
    return p;
}
} // namespace

int ReviewRepository::createSession(const QVector<PhotoRecord> &photos, const QString &sourceFolder, int currentIndex) const
{
    QSqlDatabase db = Database::instance().database();
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT INTO review_sessions (started_at, current_index, total, source_folder, finished) "
        "VALUES (:start, :idx, :total, :folder, 0)"));
    q.bindValue(QStringLiteral(":start"), nowIso());
    q.bindValue(QStringLiteral(":idx"), currentIndex);
    q.bindValue(QStringLiteral(":total"), photos.size());
    q.bindValue(QStringLiteral(":folder"), sourceFolder);
    if (!q.exec()) return 0;
    const int id = q.lastInsertId().toInt();
    if (id <= 0) return 0;
    if (saveQueue(id, photos)) return 0;
    return id;
}

Error ReviewRepository::saveQueue(int sessionId, const QVector<PhotoRecord> &photos) const
{
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    int pos = 0;
    for (const PhotoRecord &p : photos) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO review_items (session_id, photo_id, position, state) "
            "VALUES (:sid, :pid, :pos, :state)"));
        q.bindValue(QStringLiteral(":sid"), sessionId);
        q.bindValue(QStringLiteral(":pid"), p.id);
        q.bindValue(QStringLiteral(":pos"), pos++);
        q.bindValue(QStringLiteral(":state"), static_cast<int>(p.reviewState));
        if (!q.exec()) { db.rollback(); return Error::db(q.lastError().text()); }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

Error ReviewRepository::updateItemState(int sessionId, const QString &photoId, ReviewState state) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "UPDATE review_items SET state = :s WHERE session_id = :sid AND photo_id = :pid"));
    q.bindValue(QStringLiteral(":s"), static_cast<int>(state));
    q.bindValue(QStringLiteral(":sid"), sessionId);
    q.bindValue(QStringLiteral(":pid"), photoId);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error ReviewRepository::updateProgress(int sessionId, int currentIndex) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("UPDATE review_sessions SET current_index = :idx WHERE id = :id"));
    q.bindValue(QStringLiteral(":idx"), currentIndex);
    q.bindValue(QStringLiteral(":id"), sessionId);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

Error ReviewRepository::finishSession(int sessionId) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "UPDATE review_sessions SET finished = 1, finished_at = :t WHERE id = :id"));
    q.bindValue(QStringLiteral(":t"), nowIso());
    q.bindValue(QStringLiteral(":id"), sessionId);
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

ReviewSession ReviewRepository::activeSession() const
{
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral(
            "SELECT id, started_at, finished_at, current_index, total, source_folder, finished "
            "FROM review_sessions WHERE finished = 0 ORDER BY id DESC LIMIT 1")) && q.next()) {
        ReviewSession s;
        s.id = q.value(0).toInt();
        s.startedAt = QDateTime::fromString(q.value(1).toString(), Qt::ISODateWithMs);
        s.finishedAt = QDateTime::fromString(q.value(2).toString(), Qt::ISODateWithMs);
        s.currentIndex = q.value(3).toInt();
        s.total = q.value(4).toInt();
        s.sourceFolder = q.value(5).toString();
        s.finished = q.value(6).toBool();
        return s;
    }
    return ReviewSession();
}

ReviewSession ReviewRepository::session(int id) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "SELECT id, started_at, finished_at, current_index, total, source_folder, finished "
        "FROM review_sessions WHERE id = :id"));
    q.bindValue(QStringLiteral(":id"), id);
    if (q.exec() && q.next()) {
        ReviewSession s;
        s.id = q.value(0).toInt();
        s.startedAt = QDateTime::fromString(q.value(1).toString(), Qt::ISODateWithMs);
        s.finishedAt = QDateTime::fromString(q.value(2).toString(), Qt::ISODateWithMs);
        s.currentIndex = q.value(3).toInt();
        s.total = q.value(4).toInt();
        s.sourceFolder = q.value(5).toString();
        s.finished = q.value(6).toBool();
        return s;
    }
    return ReviewSession();
}

QVector<PhotoRecord> ReviewRepository::sessionPhotos(int sessionId) const
{
    QVector<PhotoRecord> result;
    QSqlQuery q(Database::instance().database());
    // 先读会话中的照片 ID 与位置，再逐条从 photos 表读取元数据。
    // 避免 JOIN 因 review_items 中的 photo_id 与 photos.id 不一致时静默返回空集。
    QSqlQuery items(Database::instance().database());
    items.prepare(QStringLiteral("SELECT photo_id FROM review_items WHERE session_id = :sid ORDER BY position"));
    items.bindValue(QStringLiteral(":sid"), sessionId);
    PhotoRepository photos;
    if (items.exec()) {
        while (items.next()) {
            const PhotoRecord p = photos.findById(items.value(0).toString());
            if (!p.id.isEmpty()) result.push_back(p);
        }
    }
    return result;
}

QHash<QString, ReviewState> ReviewRepository::sessionStates(int sessionId) const
{
    QHash<QString, ReviewState> result;
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral("SELECT photo_id, state FROM review_items WHERE session_id = :sid"));
    q.bindValue(QStringLiteral(":sid"), sessionId);
    if (q.exec()) {
        while (q.next())
            result.insert(q.value(0).toString(), static_cast<ReviewState>(q.value(1).toInt()));
    }
    return result;
}

int ReviewRepository::sessionCount() const
{
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM review_sessions")) && q.next())
        return q.value(0).toInt();
    return 0;
}

Error ReviewRepository::applyReviewResultToPhotos(int sessionId) const
{
    const QHash<QString, ReviewState> states = sessionStates(sessionId);
    PhotoRepository photos;
    QSqlDatabase db = Database::instance().database();
    if (!db.transaction()) return Error::db(db.lastError().text());
    for (auto it = states.constBegin(); it != states.constEnd(); ++it) {
        Error e = photos.setReviewState(it.key(), it.value());
        if (e) { db.rollback(); return e; }
    }
    if (!db.commit()) return Error::db(db.lastError().text());
    return Error::ok();
}

} // namespace pixora
