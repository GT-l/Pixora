#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "ReviewEngine.h"

#include <QTest>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QImage>

namespace {
QVector<pixora::PhotoRecord> seedPhotos(const QTemporaryDir &dir, int count)
{
    QVector<pixora::PhotoRecord> items;
    PhotoRepository repo;
    for (int i = 0; i < count; ++i) {
        const QString name = QStringLiteral("rev-%1.jpg").arg(i);
        const QString path = dir.filePath(name);
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::white);
        image.save(path, "JPEG");
        pixora::PhotoRecord p;
        p.id = QStringLiteral("rev-%1").arg(i);
        p.path = path;
        p.fileName = name;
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
    const auto items = seedPhotos(dir,5);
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
    const auto items = seedPhotos(dir,3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.reject();
    // 剔除只修改审阅状态，不触碰文件系统
    QCOMPARE(PhotoRepository().findById(items[0].id).reviewState, pixora::ReviewState::Rejected);
    QCOMPARE(engine.rejectedCount(), 1);
    QCOMPARE(engine.result().value(QStringLiteral("total")).toInt(), 3);
}

void TestReviewEngine::canReverseState()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.keep();
    // 返回上一张并重新标记为剔除
    engine.previous();
    engine.setState(engine.currentIndex(), static_cast<int>(pixora::ReviewState::Rejected));
    QCOMPARE(engine.keptCount(), 0);
    QCOMPARE(engine.rejectedCount(), 1);
    QCOMPARE(engine.result().value(QStringLiteral("total")).toInt(), 3);
}

void TestReviewEngine::removeProgress()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,4);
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
    QCOMPARE(engine.rejectedPhotos().size(), 1);
    QCOMPARE(engine.rejectedPhotos().first().id, items[2].id);
    QVERIFY(engine.exit());
    ReviewEngine restored;
    QVERIFY(restored.resume());
    QCOMPARE(restored.total(), 3);
    QCOMPARE(restored.currentPhotoId(), items[3].id);
    QCOMPARE(restored.result().value(QStringLiteral("total")).toInt(), 4);
    QCOMPARE(restored.idsForState(2), QStringList{items[2].id});
    QVERIFY(restored.confirm());
    QVERIFY(restored.continueReview());
    QCOMPARE(restored.total(), 3);
    QCOMPARE(restored.rejectedCount(), 0);
}

void TestReviewEngine::wrapAtEnd()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,3);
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
    const auto items = seedPhotos(dir,6);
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

void TestReviewEngine::ratingSnapshotSync()
{
    // A 组：setRatingForId 后 currentPhoto 快照的 rating 同步更新，
    // 且 NOTIFY（cursorChanged / ratingsVersionChanged）各广播一次——
    // 这是 QML 绑定 currentPhoto 的星级 Row / 中心槽位即时刷新的根基
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));

    int cursorSignals = 0;
    int versionSignals = 0;
    QObject::connect(&engine, &ReviewEngine::cursorChanged, [&]() { ++cursorSignals; });
    QObject::connect(&engine, &ReviewEngine::ratingsVersionChanged, [&]() { ++versionSignals; });

    engine.setRatingForId(items[0].id, 4);
    QCOMPARE(cursorSignals, 1);
    QCOMPARE(versionSignals, 1);
    QCOMPARE(engine.ratingsVersion(), 1);
    QCOMPARE(engine.currentPhoto().value(QStringLiteral("rating")).toInt(), 4);
    QCOMPARE(engine.photoAt(0).value(QStringLiteral("rating")).toInt(), 4);

    // 同值重复设置：不打扰任何绑定（0 次信号）
    engine.setRatingForId(items[0].id, 4);
    QCOMPARE(cursorSignals, 1);
    QCOMPARE(versionSignals, 1);
    QCOMPARE(engine.ratingsVersion(), 1);
}

void TestReviewEngine::ratingSignalCounts()
{
    // A 组：连续改两次星级 → cursorChanged / ratingsVersionChanged 各 +2
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,3);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));

    int cursorSignals = 0;
    int versionSignals = 0;
    QObject::connect(&engine, &ReviewEngine::cursorChanged, [&]() { ++cursorSignals; });
    QObject::connect(&engine, &ReviewEngine::ratingsVersionChanged, [&]() { ++versionSignals; });

    engine.setRatingForId(items[0].id, 1);
    engine.setRatingForId(items[0].id, 3);
    QCOMPARE(cursorSignals, 2);
    QCOMPARE(versionSignals, 2);
    QCOMPARE(engine.ratingsVersion(), 2);
    QCOMPARE(engine.currentPhoto().value(QStringLiteral("rating")).toInt(), 3);

    // 改非当前照片：cursorChanged 不发（currentPhoto 值未变），版本号仍递增
    engine.setRatingForId(items[2].id, 5);
    QCOMPARE(cursorSignals, 2);
    QCOMPARE(versionSignals, 3);
}

void TestReviewEngine::resumeKeepsRating()
{
    // D3：审阅内星级在设置时即写入 photos 表（经 AppController 双写链路），
    // resume 重读 photos 表后星级不丢
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/r.sqlite3"));
    const auto items = seedPhotos(dir,4);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(items), QStringLiteral("/photos")));
    engine.setRatingForId(items[1].id, 5);
    // AppController::reviewSetRating 的双写：审阅队列 + photos 表（此处直接落库模拟写完成）
    QVERIFY(!PhotoRepository().setRating(items[1].id, 5));
    QVERIFY(engine.exit());

    ReviewEngine restored;
    QVERIFY(restored.resume());
    QCOMPARE(restored.photoAt(1).value(QStringLiteral("rating")).toInt(), 5);
    QCOMPARE(restored.currentPhoto().value(QStringLiteral("rating")).toInt(), 0);  // 停在第 0 张
    QCOMPARE(PhotoRepository().findById(items[1].id).rating, 5);
}

using namespace pixora;

void TestReviewEngine::failedProgressWrite()
{
    QTemporaryDir dir;
    QVERIFY(!Database::instance().open(dir.filePath("r.sqlite3")));
    const auto photos = seedPhotos(dir, 2);
    ReviewEngine engine;
    QVERIFY(engine.start(idsOf(photos) + idsOf(photos), dir.path()));
    QCOMPARE(engine.pendingCount(), 2);
    const auto name = QStringLiteral("review-progress-%1.json").arg(engine.sessionId());
    QVERIFY(QDir(dir.path()).mkdir(name));
    QSignalSpy error(&engine, &ReviewEngine::errorOccurred);
    engine.reject();
    QCOMPARE(error.size(), 1);
    QCOMPARE(engine.rowCount(), 2);
    QCOMPARE(engine.pendingCount(), 2);
    QVERIFY(QDir(dir.path()).rmdir(name));
    engine.reject();
    QCOMPARE(engine.rowCount(), 1);
    QCOMPARE(engine.rejectedCount(), 1);
    QCOMPARE(engine.pendingCount(), 1);
    engine.keep();
    QCOMPARE(engine.keptCount(), 1);
    QCOMPARE(engine.pendingCount(), 0);
    QVERIFY(engine.confirm());
    QVERIFY(engine.exit());
    QCOMPARE(error.size(), 1);
}
