#include "MetadataStore.h"
#include "XmpMetadata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QMutexLocker>
#include <QDebug>

namespace pixora {
namespace {
QString nowIso() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); }
} // namespace

MetadataStore &MetadataStore::instance()
{
    static MetadataStore store;
    return store;
}

Error MetadataStore::initialize(const QString &dataDir, const QString &legacyDb)
{
    QMutexLocker locker(&m_mutex);
    m_dataDir = dataDir;
    QDir().mkpath(m_dataDir);
    m_ready = true;
    locker.unlock();

    if (!legacyDb.isEmpty() && QFile::exists(legacyDb)) {
        const Error e = migrateLegacyAndCleanup(legacyDb, m_dataDir);
        if (e) {
            qWarning() << "[Metadata] 旧数据库迁移失败，已保留旧库：" << e.message();
            return e;
        }
    }
    return Error::ok();
}

bool MetadataStore::isReady() const { return m_ready; }
QString MetadataStore::dataDir() const { return m_dataDir; }

QByteArray MetadataStore::readJsonFile(const QString &name) const
{
    QFile f(QDir(m_dataDir).filePath(name));
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

Error MetadataStore::writeJsonFile(const QString &name, const QByteArray &bytes) const
{
    QSaveFile f(QDir(m_dataDir).filePath(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Error::io(QStringLiteral("无法写入 %1：%2").arg(name, f.errorString()));
    if (f.write(bytes) != bytes.size() || !f.commit())
        return Error::io(QStringLiteral("写入 %1 失败：%2").arg(name, f.errorString()));
    return Error::ok();
}

QJsonObject MetadataStore::loadState() const
{
    const QByteArray bytes = readJsonFile(QStringLiteral("state.json"));
    if (bytes.isEmpty()) return QJsonObject();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return QJsonObject();
    return doc.object();
}

Error MetadataStore::saveState(const QJsonObject &state) const
{
    return writeJsonFile(QStringLiteral("state.json"), QJsonDocument(state).toJson(QJsonDocument::Compact));
}

QJsonArray MetadataStore::loadHistory() const
{
    const QByteArray bytes = readJsonFile(QStringLiteral("history.json"));
    if (bytes.isEmpty()) return QJsonArray();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    return (err.error == QJsonParseError::NoError && doc.isArray()) ? doc.array() : QJsonArray();
}

Error MetadataStore::saveHistory(const QJsonArray &history) const
{
    return writeJsonFile(QStringLiteral("history.json"), QJsonDocument(history).toJson(QJsonDocument::Compact));
}

PhotoRecord MetadataStore::recordFromJson(const QJsonObject &o) const
{
    return PhotoRecord::fromJson(o);
}

void MetadataStore::registerPhotos(const QVector<PhotoRecord> &photos)
{
    QMutexLocker locker(&m_mutex);
    for (PhotoRecord p : photos) {
        const XmpMetadata::Meta meta = XmpMetadata::read(p.path);
        if (meta.found) {
            p.rating = meta.rating;
            p.colorLabel = meta.color;
            p.reviewState = meta.state;
        }
        m_records.insert(p.id, p);
    }
}

void MetadataStore::upsert(const PhotoRecord &photo)
{
    QMutexLocker locker(&m_mutex);
    m_records.insert(photo.id, photo);
}

PhotoRecord MetadataStore::findById(const QString &id) const
{
    QMutexLocker locker(&m_mutex);
    return m_records.value(id);
}

PhotoRecord MetadataStore::findByPath(const QString &path) const
{
    QMutexLocker locker(&m_mutex);
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it) {
        if (it.value().path == path) return it.value();
    }
    return PhotoRecord();
}

QVector<PhotoRecord> MetadataStore::all() const
{
    QMutexLocker locker(&m_mutex);
    QVector<PhotoRecord> result;
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it) result.push_back(it.value());
    return result;
}

QVector<PhotoRecord> MetadataStore::byFolder(const QString &folderPath) const
{
    const QString prefix = QDir::cleanPath(folderPath) + QLatin1Char('/');
    QMutexLocker locker(&m_mutex);
    QVector<PhotoRecord> result;
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it) {
        if (it.value().path.startsWith(prefix)) result.push_back(it.value());
    }
    return result;
}

QStringList MetadataStore::folders() const
{
    QMutexLocker locker(&m_mutex);
    QStringList result;
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it) {
        const QString dir = QFileInfo(it.value().path).absolutePath();
        if (!result.contains(dir)) result.push_back(dir);
    }
    result.sort();
    return result;
}

int MetadataStore::count() const
{
    QMutexLocker locker(&m_mutex);
    return m_records.size();
}

void MetadataStore::removeMissing(const QStringList &existingPaths)
{
    const QSet<QString> keep(existingPaths.begin(), existingPaths.end());
    QMutexLocker locker(&m_mutex);
    for (auto it = m_records.begin(); it != m_records.end();) {
        if (!keep.contains(it.value().path)) it = m_records.erase(it);
        else ++it;
    }
}

Error MetadataStore::setRating(const QString &id, int rating)
{
    QMutexLocker locker(&m_mutex);
    auto it = m_records.find(id);
    if (it == m_records.end()) return Error::io(QStringLiteral("未找到照片：%1").arg(id));
    const int value = qBound(0, rating, 5);
    const Error e = XmpMetadata::write(it.value().path, value, it.value().colorLabel, it.value().reviewState);
    if (e) return e;
    it.value().rating = value;
    return Error::ok();
}

Error MetadataStore::setColorLabel(const QString &id, ColorLabel label)
{
    QMutexLocker locker(&m_mutex);
    auto it = m_records.find(id);
    if (it == m_records.end()) return Error::io(QStringLiteral("未找到照片：%1").arg(id));
    const ColorLabel value = static_cast<ColorLabel>(qBound(0, static_cast<int>(label), 6));
    const Error e = XmpMetadata::write(it.value().path, it.value().rating, value, it.value().reviewState);
    if (e) return e;
    it.value().colorLabel = value;
    return Error::ok();
}

Error MetadataStore::setReviewState(const QString &id, ReviewState state)
{
    QMutexLocker locker(&m_mutex);
    auto it = m_records.find(id);
    if (it == m_records.end()) return Error::io(QStringLiteral("未找到照片：%1").arg(id));
    const ReviewState value = static_cast<ReviewState>(qBound(0, static_cast<int>(state), 2));
    const Error e = XmpMetadata::write(it.value().path, it.value().rating, it.value().colorLabel, value);
    if (e) return e;
    it.value().reviewState = value;
    return Error::ok();
}

Error MetadataStore::setPixelSize(const QString &id, int width, int height)
{
    QMutexLocker locker(&m_mutex);
    auto it = m_records.find(id);
    if (it == m_records.end()) return Error::io(QStringLiteral("未找到照片：%1").arg(id));
    it.value().width = width;
    it.value().height = height;
    return Error::ok();
}

Error MetadataStore::setExifJson(const QString &id, const QString &)
{
    QMutexLocker locker(&m_mutex);
    if (!m_records.contains(id)) return Error::io(QStringLiteral("未找到照片：%1").arg(id));
    return Error::ok();
}

int MetadataStore::createSession(const QVector<PhotoRecord> &photos, const QString &sourceFolder, int currentIndex)
{
    QMutexLocker locker(&m_mutex);
    QJsonObject state = loadState();
    QJsonArray sessions = state.value(QStringLiteral("sessions")).toArray();
    const int id = state.value(QStringLiteral("nextSessionId")).toInt(1);
    QJsonArray items;
    for (const PhotoRecord &p : photos) {
        QJsonObject item;
        item.insert(QStringLiteral("photo"), p.toJson());
        item.insert(QStringLiteral("state"), static_cast<int>(p.reviewState));
        items.push_back(item);
    }
    QJsonObject s;
    s.insert(QStringLiteral("id"), id);
    s.insert(QStringLiteral("startedAt"), nowIso());
    s.insert(QStringLiteral("finishedAt"), QString());
    s.insert(QStringLiteral("currentIndex"), currentIndex);
    s.insert(QStringLiteral("total"), photos.size());
    s.insert(QStringLiteral("sourceFolder"), sourceFolder);
    s.insert(QStringLiteral("finished"), false);
    s.insert(QStringLiteral("items"), items);
    sessions.push_back(s);
    state.insert(QStringLiteral("sessions"), sessions);
    state.insert(QStringLiteral("nextSessionId"), id + 1);
    if (saveState(state)) return 0;
    return id;
}

Error MetadataStore::saveQueue(int sessionId, const QVector<PhotoRecord> &photos)
{
    QMutexLocker locker(&m_mutex);
    QJsonObject state = loadState();
    QJsonArray sessions = state.value(QStringLiteral("sessions")).toArray();
    for (int i = 0; i < sessions.size(); ++i) {
        QJsonObject s = sessions.at(i).toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        QJsonArray items;
        for (const PhotoRecord &p : photos) {
            QJsonObject item;
            item.insert(QStringLiteral("photo"), p.toJson());
            item.insert(QStringLiteral("state"), static_cast<int>(p.reviewState));
            items.push_back(item);
        }
        s.insert(QStringLiteral("items"), items);
        sessions[i] = s;
        state.insert(QStringLiteral("sessions"), sessions);
        return saveState(state);
    }
    return Error::io(QStringLiteral("审阅会话不存在：%1").arg(sessionId));
}

Error MetadataStore::updateItemState(int sessionId, const QString &photoId, ReviewState state)
{
    QMutexLocker locker(&m_mutex);
    QJsonObject root = loadState();
    QJsonArray sessions = root.value(QStringLiteral("sessions")).toArray();
    for (int i = 0; i < sessions.size(); ++i) {
        QJsonObject s = sessions.at(i).toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        QJsonArray items = s.value(QStringLiteral("items")).toArray();
        bool changed = false;
        for (int j = 0; j < items.size(); ++j) {
            QJsonObject item = items.at(j).toObject();
            if (item.value(QStringLiteral("photo")).toObject().value(QStringLiteral("id")).toString() != photoId) continue;
            item.insert(QStringLiteral("state"), static_cast<int>(state));
            items[j] = item;
            changed = true;
        }
        if (!changed) return Error::io(QStringLiteral("会话中未找到照片：%1").arg(photoId));
        s.insert(QStringLiteral("items"), items);
        sessions[i] = s;
        root.insert(QStringLiteral("sessions"), sessions);
        return saveState(root);
    }
    return Error::io(QStringLiteral("审阅会话不存在：%1").arg(sessionId));
}

Error MetadataStore::updateProgress(int sessionId, int currentIndex)
{
    QMutexLocker locker(&m_mutex);
    QJsonObject root = loadState();
    QJsonArray sessions = root.value(QStringLiteral("sessions")).toArray();
    for (int i = 0; i < sessions.size(); ++i) {
        QJsonObject s = sessions.at(i).toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        s.insert(QStringLiteral("currentIndex"), currentIndex);
        sessions[i] = s;
        root.insert(QStringLiteral("sessions"), sessions);
        return saveState(root);
    }
    return Error::ok();
}

Error MetadataStore::finishSession(int sessionId)
{
    QMutexLocker locker(&m_mutex);
    QJsonObject root = loadState();
    QJsonArray sessions = root.value(QStringLiteral("sessions")).toArray();
    for (int i = 0; i < sessions.size(); ++i) {
        QJsonObject s = sessions.at(i).toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        s.insert(QStringLiteral("finished"), true);
        s.insert(QStringLiteral("finishedAt"), nowIso());
        sessions[i] = s;
        root.insert(QStringLiteral("sessions"), sessions);
        return saveState(root);
    }
    return Error::ok();
}

ReviewSession MetadataStore::activeSession() const
{
    QMutexLocker locker(&m_mutex);
    const QJsonArray sessions = loadState().value(QStringLiteral("sessions")).toArray();
    for (int i = sessions.size() - 1; i >= 0; --i) {
        const QJsonObject s = sessions.at(i).toObject();
        if (s.value(QStringLiteral("finished")).toBool()) continue;
        ReviewSession out;
        out.id = s.value(QStringLiteral("id")).toInt();
        out.startedAt = QDateTime::fromString(s.value(QStringLiteral("startedAt")).toString(), Qt::ISODateWithMs);
        out.finishedAt = QDateTime::fromString(s.value(QStringLiteral("finishedAt")).toString(), Qt::ISODateWithMs);
        out.currentIndex = s.value(QStringLiteral("currentIndex")).toInt();
        out.total = s.value(QStringLiteral("total")).toInt();
        out.sourceFolder = s.value(QStringLiteral("sourceFolder")).toString();
        out.finished = false;
        return out;
    }
    return ReviewSession();
}

ReviewSession MetadataStore::session(int id) const
{
    QMutexLocker locker(&m_mutex);
    const QJsonArray sessions = loadState().value(QStringLiteral("sessions")).toArray();
    for (const QJsonValue &v : sessions) {
        const QJsonObject s = v.toObject();
        if (s.value(QStringLiteral("id")).toInt() != id) continue;
        ReviewSession out;
        out.id = id;
        out.startedAt = QDateTime::fromString(s.value(QStringLiteral("startedAt")).toString(), Qt::ISODateWithMs);
        out.finishedAt = QDateTime::fromString(s.value(QStringLiteral("finishedAt")).toString(), Qt::ISODateWithMs);
        out.currentIndex = s.value(QStringLiteral("currentIndex")).toInt();
        out.total = s.value(QStringLiteral("total")).toInt();
        out.sourceFolder = s.value(QStringLiteral("sourceFolder")).toString();
        out.finished = s.value(QStringLiteral("finished")).toBool();
        return out;
    }
    return ReviewSession();
}

QVector<PhotoRecord> MetadataStore::sessionPhotos(int sessionId) const
{
    QMutexLocker locker(&m_mutex);
    const QJsonArray sessions = loadState().value(QStringLiteral("sessions")).toArray();
    QVector<PhotoRecord> out;
    for (const QJsonValue &v : sessions) {
        const QJsonObject s = v.toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        for (const QJsonValue &iv : s.value(QStringLiteral("items")).toArray()) {
            const QJsonObject item = iv.toObject();
            PhotoRecord p = recordFromJson(item.value(QStringLiteral("photo")).toObject());
            // 星级/标签以当前文件为准，不返回会话创建时的旧快照
            const auto live = m_records.constFind(p.id);
            if (live != m_records.constEnd()) p = live.value();
            out.push_back(p);
        }
        break;
    }
    return out;
}

QHash<QString, ReviewState> MetadataStore::sessionStates(int sessionId) const
{
    QMutexLocker locker(&m_mutex);
    const QJsonArray sessions = loadState().value(QStringLiteral("sessions")).toArray();
    QHash<QString, ReviewState> out;
    for (const QJsonValue &v : sessions) {
        const QJsonObject s = v.toObject();
        if (s.value(QStringLiteral("id")).toInt() != sessionId) continue;
        for (const QJsonValue &iv : s.value(QStringLiteral("items")).toArray()) {
            const QJsonObject item = iv.toObject();
            const QString id = item.value(QStringLiteral("photo")).toObject().value(QStringLiteral("id")).toString();
            out.insert(id, static_cast<ReviewState>(qBound(0, item.value(QStringLiteral("state")).toInt(), 2)));
        }
        break;
    }
    return out;
}

int MetadataStore::sessionCount() const
{
    QMutexLocker locker(&m_mutex);
    return loadState().value(QStringLiteral("sessions")).toArray().size();
}

Error MetadataStore::applyReviewResultToPhotos(int sessionId)
{
    const QHash<QString, ReviewState> states = sessionStates(sessionId);
    for (auto it = states.constBegin(); it != states.constEnd(); ++it) {
        const Error e = setReviewState(it.key(), it.value());
        if (e) return e;
    }
    return Error::ok();
}

Error MetadataStore::logOperation(const QString &kind, const QString &source, const QString &target,
                                  bool success, const QString &error)
{
    QMutexLocker locker(&m_mutex);
    QJsonArray history = loadHistory();
    QJsonObject entry;
    entry.insert(QStringLiteral("kind"), kind);
    entry.insert(QStringLiteral("source"), source);
    entry.insert(QStringLiteral("target"), target);
    entry.insert(QStringLiteral("success"), success);
    entry.insert(QStringLiteral("error"), error);
    entry.insert(QStringLiteral("created_at"), nowIso());
    history.push_back(entry);
    while (history.size() > 500) history.removeFirst();
    return saveHistory(history);
}

QVector<QJsonObject> MetadataStore::recentOperations(int limit) const
{
    QMutexLocker locker(&m_mutex);
    QJsonArray history = loadHistory();
    QVector<QJsonObject> out;
    for (int i = history.size() - 1; i >= 0 && out.size() < limit; --i) out.push_back(history.at(i).toObject());
    return out;
}

int MetadataStore::operationCount() const
{
    QMutexLocker locker(&m_mutex);
    return loadHistory().size();
}

Error MetadataStore::migrateLegacyAndCleanup(const QString &legacyDb, const QString &dataDir)
{
    // 一次性只读迁移：把旧库里的星级/标签/审阅状态写进文件 XMP。
    // 迁移成功后才删除旧库，绝不先删后迁。
    const QString connection = QStringLiteral("pixora-legacy-%1").arg(qHash(legacyDb));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setDatabaseName(legacyDb);
        if (!db.open())
            return Error::db(QStringLiteral("旧数据库打开失败：%1").arg(db.lastError().text()));
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("SELECT path, rating, color_label, review_state FROM photos"))) {
            const QString msg = q.lastError().text();
            db.close();
            QSqlDatabase::removeDatabase(connection);
            return Error::db(QStringLiteral("读取旧数据库失败：%1").arg(msg));
        }
        int migrated = 0;
        while (q.next()) {
            const QString path = q.value(0).toString();
            if (path.isEmpty() || !QFile::exists(path)) continue;
            const int rating = q.value(1).toInt();
            const auto color = static_cast<ColorLabel>(qBound(0, q.value(2).toInt(), 6));
            const auto state = static_cast<ReviewState>(qBound(0, q.value(3).toInt(), 2));
            if (rating == 0 && color == ColorLabel::None && state == ReviewState::Pending) continue;
            const Error e = XmpMetadata::write(path, rating, color, state);
            if (e) {
                db.close();
                QSqlDatabase::removeDatabase(connection);
                return Error::db(QStringLiteral("旧评级迁移失败（%1）：%2").arg(path, e.message()));
            }
            ++migrated;
        }
        qInfo() << "[Metadata] 旧数据库迁移完成，写入 XMP 的照片数：" << migrated;
        db.close();
    }
    QSqlDatabase::removeDatabase(connection);

    // 只在迁移成功后清理：旧库 + WAL/SHM + 更新半成品
    for (const QString &suffix : { QString(), QStringLiteral("-wal"), QStringLiteral("-shm") }) {
        const QString f = legacyDb + suffix;
        if (QFile::exists(f) && !QFile::remove(f))
            qWarning() << "[Metadata] 无法删除旧文件：" << f;
    }
    const QString updateDir = QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))
                                  .filePath(QStringLiteral("PixoraUpdates"));
    for (const QFileInfo &fi : QDir(updateDir).entryInfoList({ QStringLiteral("*.part") }, QDir::Files)) {
        if (!QFile::remove(fi.absoluteFilePath()))
            qWarning() << "[Metadata] 无法删除更新半成品：" << fi.absoluteFilePath();
    }
    qInfo() << "[Metadata] 已清理旧数据库与更新半成品；状态目录：" << dataDir;
    return Error::ok();
}

} // namespace pixora
