#include "Database.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QThread>

namespace pixora {

Database::Database(QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("pixora-main"))
{
}

Database &Database::instance()
{
    static Database db;
    return db;
}

int Database::schemaVersion() { return 1; }

Error Database::open(const QString &dbPath)
{
    m_path = dbPath;
    const QFileInfo fi(dbPath);
    if (!fi.absoluteDir().exists() && !QDir().mkpath(fi.absolutePath()))
        return Error::io(QStringLiteral("无法创建数据库目录：%1").arg(fi.absolutePath()));

    if (QSqlDatabase::contains(m_connectionName))
        QSqlDatabase::removeDatabase(m_connectionName);

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(dbPath);
    if (!db.open()) {
        m_lastError = db.lastError().text();
        return Error::db(QStringLiteral("数据库打开失败：%1").arg(m_lastError));
    }

    // SQLite 常用性能与一致性参数
    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL;"));
    q.exec(QStringLiteral("PRAGMA foreign_keys=ON;"));
    q.exec(QStringLiteral("PRAGMA busy_timeout=5000;"));

    const int from = userVersion();
    if (from == 0) {
        Error err = createSchema();
        if (err) return err;
    } else if (from < schemaVersion()) {
        Error err = migrate(from);
        if (err) return err;
    }
    m_lastError.clear();
    return Error::ok();
}

bool Database::isOpen() const
{
    return QSqlDatabase::contains(m_connectionName) && database().isOpen();
}

QString Database::lastError() const { return m_lastError; }
QString Database::path() const { return m_path; }

QSqlDatabase Database::database() const
{
    // D1：QSqlDatabase 连接禁止跨线程使用。GUI/主线程用主连接；
    // QtConcurrent 工作线程按线程 id 建立独立连接（懒创建、同线程内复用），
    // 使 PhotoRepository 等可安全在 QtConcurrent::run 中做 SQLite 写入。
    if (QThread::currentThread() == QCoreApplication::instance()->thread())
        return QSqlDatabase::database(m_connectionName, false);

    // 连接名同时绑定线程与库路径：Database::open 换库（如测试用例切换临时目录）时，
    // 线程池复用的旧线程不会命中指向旧库文件的过期连接
    const QString workerName = QStringLiteral("pixora-worker-%1-%2")
        .arg(reinterpret_cast<quintptr>(QThread::currentThreadId()))
        .arg(qHash(m_path));
    if (!QSqlDatabase::contains(workerName)) {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), workerName);
        db.setDatabaseName(m_path);
        if (!db.open()) {
            m_lastError = db.lastError().text();
            qWarning() << "[Database] 工作线程连接打开失败：" << m_lastError;
            return QSqlDatabase();
        }
        // WAL 是库级持久属性（主连接已开启）；busy_timeout / foreign_keys 为连接级，需逐连接设置
        QSqlQuery q(db);
        q.exec(QStringLiteral("PRAGMA busy_timeout=5000;"));
        q.exec(QStringLiteral("PRAGMA foreign_keys=ON;"));
    }
    return QSqlDatabase::database(workerName, false);
}

bool Database::transaction() { return database().transaction(); }
bool Database::commit() { return database().commit(); }
bool Database::rollback() { return database().rollback(); }

int Database::userVersion() const
{
    QSqlQuery q(database());
    if (q.exec(QStringLiteral("PRAGMA user_version;")) && q.next())
        return q.value(0).toInt();
    return 0;
}

Error Database::createSchema()
{
    QSqlDatabase db = database();
    const QStringList statements = {
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS folders (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    path TEXT NOT NULL UNIQUE,
    name TEXT NOT NULL,
    favorite INTEGER NOT NULL DEFAULT 0,
    last_visited TEXT,
    created_at TEXT NOT NULL
);)SQL"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS photos (
    id TEXT PRIMARY KEY,
    path TEXT NOT NULL UNIQUE,
    file_name TEXT NOT NULL,
    format TEXT NOT NULL,
    file_size INTEGER NOT NULL DEFAULT 0,
    width INTEGER NOT NULL DEFAULT 0,
    height INTEGER NOT NULL DEFAULT 0,
    modified TEXT,
    captured TEXT,
    rating INTEGER NOT NULL DEFAULT 0,
    color_label INTEGER NOT NULL DEFAULT 0,
    review_state INTEGER NOT NULL DEFAULT 0,
    exif_json TEXT,
    updated_at TEXT NOT NULL
);)SQL"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS review_sessions (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    started_at TEXT NOT NULL,
    finished_at TEXT,
    current_index INTEGER NOT NULL DEFAULT 0,
    total INTEGER NOT NULL DEFAULT 0,
    source_folder TEXT,
    finished INTEGER NOT NULL DEFAULT 0
);)SQL"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS review_items (
    session_id INTEGER NOT NULL,
    photo_id TEXT NOT NULL,
    position INTEGER NOT NULL,
    state INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (session_id, photo_id),
    FOREIGN KEY (session_id) REFERENCES review_sessions(id) ON DELETE CASCADE
);)SQL"),
        QStringLiteral(R"SQL(
CREATE TABLE IF NOT EXISTS operation_history (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    kind TEXT NOT NULL,
    source TEXT NOT NULL,
    target TEXT NOT NULL,
    success INTEGER NOT NULL DEFAULT 0,
    error TEXT,
    created_at TEXT NOT NULL
);)SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_photos_rating ON photos(rating);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_photos_color ON photos(color_label);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_photos_state ON photos(review_state);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_photos_folder ON photos(path);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_review_items_session ON review_items(session_id, position);"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_history_created ON operation_history(created_at);"),
        QStringLiteral("PRAGMA user_version = 1;")
    };

    if (!db.transaction()) {
        m_lastError = db.lastError().text();
        return Error::db(QStringLiteral("开启建库事务失败：%1").arg(m_lastError));
    }
    for (const QString &sql : statements) {
        QSqlQuery q(db);
        if (!q.exec(sql)) {
            m_lastError = q.lastError().text();
            db.rollback();
            return Error::db(QStringLiteral("建库失败：%1 | SQL=%2").arg(m_lastError, sql.left(80)));
        }
    }
    if (!db.commit()) {
        m_lastError = db.lastError().text();
        return Error::db(QStringLiteral("提交建库事务失败：%1").arg(m_lastError));
    }
    return Error::ok();
}

Error Database::migrate(int fromVersion)
{
    // v1 为首个正式版本；后续迁移在此按版本顺序追加，禁止破坏已有数据结构。
    Q_UNUSED(fromVersion)
    QSqlQuery q(database());
    if (!q.exec(QStringLiteral("PRAGMA user_version = 1;"))) {
        m_lastError = q.lastError().text();
        return Error::db(m_lastError);
    }
    return Error::ok();
}

} // namespace pixora
