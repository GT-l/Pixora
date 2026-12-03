#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "ReviewEngine.h"

#include <QTest>
#include <QTemporaryDir>

namespace {
QVector<pixora::PhotoRecord> seedPhotos(int count)
{
    QVector<pixora::PhotoRecord> items;
    PhotoRepository repo;
    for (int i = 0; i < count; ++i) {
        pixora::PhotoRecord p;
        p.id = QStringLiteral("rev-%1").arg(i);
        p.path = QStringLiteral("/photos/rev-%1.jpg").arg(i);
        p.fileName = QStringLiteral("rev-%1.jpg").arg(i);
        p.format = QStringLiteral("JPEG");
        repo.upsert(p);
        items.push_back(p);
    }
    return items;
}

QStringList idsOf(const QVector<pixora::PhotoRecord> &items)
{
    QStringList ids;
    for (const pixora::PhotoRecord &p : items) ids << p.id;
    return ids;
}
}

void TestReviewEngine::initTestCase() {}
void TestReviewEngine::cleanupTestCase() {}

void TestReviewEngine::keepAndReject()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(5);
    ReviewEngine engine;

    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    QVERIFY(engine.active());
    QCOMPARE(engine.total(), 5);
    QCOMPARE(engine.currentIndex(), 0);

    engine.keep();   // 保留第 0 张，前进到第 1 张
    QCOMPARE(engine.keptCount(), 1);
    QCOMPARE(engine.currentIndex(), 1);

    engine.next();
    QCOMPARE(engine.currentIndex(), 2);
    engine.previous();
    QCOMPARE(engine.currentIndex(), 1);

    const int before = engine.total();
    engine.reject();  // 剔除第 1 张
    QCOMPARE(engine.total(), before - 1);
    QCOMPARE(engine.rejectedCount(), 1);
    QCOMPARE(engine.keptCount(), 1);
}

void TestReviewEngine::noPhysicalDelete()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.reject();
    // 剔除只修改审阅状态，不触碰文件系统
    QCOMPARE(PhotoRepository().findById(items[0].id).reviewState, pixora::ReviewState::Rejected);
    QCOMPARE(engine.rejectedCount(), 1);
}

void TestReviewEngine::canReverseState()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.keep();
    // 返回上一张并重新标记为剔除
    engine.previous();
    engine.setState(engine.currentIndex(), static_cast<int>(pixora::ReviewState::Rejected));
    QCOMPARE(engine.keptCount(), 0);
    QCOMPARE(engine.rejectedCount(), 1);
}

void TestReviewEngine::removeProgress()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(4);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.next();
    engine.next();
    const int index = engine.currentIndex();
    engine.reject();
    // 剔除后索引不得越界
    QVERIFY(engine.currentIndex() >= 0);
    QVERIFY(engine.currentIndex() < engine.total());
    QVERIFY(engine.currentIndex() <= index);
}

void TestReviewEngine::wrapAtEnd()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));

    engine.next();
    engine.next();
    QCOMPARE(engine.currentIndex(), 2);
    engine.nextWrapping();               // 末尾之后回到第一张
    QCOMPARE(engine.currentIndex(), 0);
    QCOMPARE(engine.total(), 3);         // 循环不改变队列
}

void TestReviewEngine::sessionPersist()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(6);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.keep();
    engine.next();
    const int index = engine.currentIndex();
    QVERIFY(engine.exit());
    QVERIFY(!engine.active());
    QVERIFY(engine.canResume());

    ReviewEngine restored;
    QVERIFY(restored.resume());
    QVERIFY(restored.active());
    QCOMPARE(restored.currentIndex(), index);
    QCOMPARE(restored.keptCount(), 1);
    QCOMPARE(restored.total(), 6);

    QVERIFY(restored.confirm());
    QVERIFY(restored.finished());
    QVERIFY(!restored.canResume());
}

#include "tst_reviewengine.moc"
using namespace pixora;
