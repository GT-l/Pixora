#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "ReviewRepository.h"
#include "OperationRepository.h"
#include "FileScanner.h"

#include <QTest>
#include <QSqlQuery>
#include <QTemporaryDir>

static QString testDbPath(const QTemporaryDir &dir)
{
    return dir.path() + QStringLiteral("/test.sqlite3");
}

void TestDatabase::initTestCase() {}
void TestDatabase::cleanupTestCase() {}

void TestDatabase::schema()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(!Database::instance().open(testDbPath(dir)));
    QVERIFY(Database::instance().isOpen());
    QCOMPARE(Database::instance().userVersion(), Database::schemaVersion());

    // 关键表必须存在
    QSqlQuery q(Database::instance().database());
    QVERIFY(q.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type='table' ORDER BY name")));
    QStringList tables;
    while (q.next()) tables << q.value(0).toString();
    QVERIFY(tables.contains(QStringLiteral("photos")));
    QVERIFY(tables.contains(QStringLiteral("review_sessions")));
    QVERIFY(tables.contains(QStringLiteral("review_items")));
    QVERIFY(tables.contains(QStringLiteral("operation_history")));
}

void TestDatabase::photoCrud()
{
    QTemporaryDir dir;
    Database::instance().open(testDbPath(dir));
    PhotoRepository repo;
    QCOMPARE(repo.count(), 0);

    pixora::PhotoRecord p;
    p.id = QStringLiteral("test-photo-1");
    p.path = QStringLiteral("/photos/a.jpg");
    p.fileName = QStringLiteral("a.jpg");
    p.format = QStringLiteral("JPEG");
    p.fileSize = 1024;
    p.width = 4000;
    p.height = 3000;
    QVERIFY(!repo.upsert(p));
    QCOMPARE(repo.count(), 1);

    const pixora::PhotoRecord loaded = repo.findById(p.id);
    QCOMPARE(loaded.path, p.path);
    QCOMPARE(loaded.fileSize, 1024LL);

    QVERIFY(!repo.setRating(p.id, 4));
    QCOMPARE(repo.findById(p.id).rating, 4);
    QVERIFY(!repo.setColorLabel(p.id, pixora::ColorLabel::Green));
    QCOMPARE(static_cast<int>(repo.findById(p.id).colorLabel), static_cast<int>(pixora::ColorLabel::Green));
}

void TestDatabase::reviewSession()
{
    QTemporaryDir dir;
    Database::instance().open(testDbPath(dir));
    PhotoRepository photos;
    QVector<pixora::PhotoRecord> items;
    for (int i = 0; i < 3; ++i) {
        pixora::PhotoRecord p;
        p.id = QStringLiteral("s%1").arg(i);
        p.path = QStringLiteral("/photos/s%1.jpg").arg(i);
        p.fileName = QStringLiteral("s%1.jpg").arg(i);
        p.format = QStringLiteral("JPEG");
        photos.upsert(p);
        items.push_back(p);
    }
    ReviewRepository sessions;
    const int id = sessions.createSession(items, QStringLiteral("/photos"), 0);
    QVERIFY(id > 0);
    QCOMPARE(sessions.sessionCount(), 1);
    QCOMPARE(sessions.sessionPhotos(id).size(), 3);

    QVERIFY(!sessions.updateItemState(id, items[0].id, pixora::ReviewState::Kept));
    QCOMPARE(sessions.sessionStates(id).value(items[0].id), pixora::ReviewState::Kept);

    QVERIFY(!sessions.updateProgress(id, 2));
    QCOMPARE(sessions.activeSession().currentIndex, 2);

    QVERIFY(!sessions.applyReviewResultToPhotos(id));
    QCOMPARE(photos.findById(items[0].id).reviewState, pixora::ReviewState::Kept);

    QVERIFY(!sessions.finishSession(id));
    // 会话完成后不应再作为活跃会话返回
    QCOMPARE(sessions.activeSession().id, 0);
}

#include "tst_database.moc"
using namespace pixora;
