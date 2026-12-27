#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "ReviewRepository.h"
#include "OperationRepository.h"
#include "XmpMetadata.h"
#include "MetadataStore.h"

#include <QTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QImage>
#include <QFile>
#include <QFileInfo>

static QString testDbPath(const QTemporaryDir &dir)
{
    return dir.path() + QStringLiteral("/test.sqlite3");
}

static QString makeJpeg(const QTemporaryDir &dir, const QString &name)
{
    const QString path = dir.filePath(name);
    QImage image(16, 16, QImage::Format_RGB32);
    image.fill(Qt::white);
    if (!image.save(path, "JPEG")) return QString();
    return path;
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
    // v1.6：数据落在 JSON，不应再出现 sqlite 文件
    QVERIFY(!QFile::exists(testDbPath(dir)));
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("state.json")))
            || MetadataStore::instance().dataDir() == dir.path());
}

void TestDatabase::photoCrud()
{
    QTemporaryDir dir;
    Database::instance().open(testDbPath(dir));
    PhotoRepository repo;
    QCOMPARE(repo.count(), 0);

    const QString jpeg = makeJpeg(dir, QStringLiteral("a.jpg"));
    QVERIFY(!jpeg.isEmpty());
    pixora::PhotoRecord p;
    p.id = QStringLiteral("test-photo-1");
    p.path = jpeg;
    p.fileName = QStringLiteral("a.jpg");
    p.format = QStringLiteral("JPEG");
    p.fileSize = QFileInfo(jpeg).size();
    p.width = 16;
    p.height = 16;
    QVERIFY(!repo.upsert(p));
    QCOMPARE(repo.count(), 1);

    const pixora::PhotoRecord loaded = repo.findById(p.id);
    QCOMPARE(loaded.path, jpeg);

    QVERIFY(!repo.setRating(p.id, 4));
    QCOMPARE(repo.findById(p.id).rating, 4);
    QCOMPARE(XmpMetadata::read(jpeg).rating, 4);   // 星级必须真的写进文件
    QVERIFY(!repo.setColorLabel(p.id, pixora::ColorLabel::Green));
    QCOMPARE(static_cast<int>(repo.findById(p.id).colorLabel), static_cast<int>(pixora::ColorLabel::Green));

    // 重新读文件：星级/标签必须能从 XMP 恢复，不依赖任何内部状态
    pixora::PhotoRecord rescanned = p;
    rescanned.rating = 0;
    rescanned.colorLabel = pixora::ColorLabel::None;
    MetadataStore::instance().registerPhotos({ rescanned });
    QCOMPARE(repo.findById(p.id).rating, 4);
    QCOMPARE(static_cast<int>(repo.findById(p.id).colorLabel), static_cast<int>(pixora::ColorLabel::Green));

    // RAW 用 sidecar：不碰原文件
    const QString raw = dir.filePath(QStringLiteral("B.NEF"));
    QFile f(raw);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("II*\0not-a-real-nef", 15);
    f.close();
    QVERIFY(repo.setRating(QStringLiteral("missing"), 3));   // 不存在 id 应报错
    QVERIFY(!XmpMetadata::write(raw, 5, pixora::ColorLabel::Blue, pixora::ReviewState::Kept));
    const QString side = XmpMetadata::sidecarPath(raw);
    QVERIFY(QFile::exists(side));
    QCOMPARE(XmpMetadata::read(raw).rating, 5);
    QCOMPARE(XmpMetadata::read(raw).color, pixora::ColorLabel::Blue);
    QFile rawFile(raw);
    QVERIFY(rawFile.open(QIODevice::ReadOnly));
    QCOMPARE(rawFile.readAll(), QByteArray("II*\0not-a-real-nef", 15));
}

void TestDatabase::reviewSession()
{
    QTemporaryDir dir;
    Database::instance().open(testDbPath(dir));
    PhotoRepository photos;
    QVector<pixora::PhotoRecord> items;
    for (int i = 0; i < 3; ++i) {
        pixora::PhotoRecord p;
        const QString path = makeJpeg(dir, QStringLiteral("s%1.jpg").arg(i));
        QVERIFY(!path.isEmpty());
        p.id = QStringLiteral("s%1").arg(i);
        p.path = path;
        p.fileName = QFileInfo(path).fileName();
        p.format = QStringLiteral("JPEG");
        photos.upsert(p);
        items.push_back(p);
    }
    ReviewRepository sessions;
    const int id = sessions.createSession(items, dir.path(), 0);
    QVERIFY(id > 0);
    QCOMPARE(sessions.sessionCount(), 1);
    QCOMPARE(sessions.sessionPhotos(id).size(), 3);

    QVERIFY(!sessions.updateItemState(id, items[0].id, pixora::ReviewState::Kept));
    QCOMPARE(sessions.sessionStates(id).value(items[0].id), pixora::ReviewState::Kept);

    QVERIFY(!sessions.updateProgress(id, 2));
    QCOMPARE(sessions.activeSession().currentIndex, 2);

    QVERIFY(!sessions.applyReviewResultToPhotos(id));
    QCOMPARE(photos.findById(items[0].id).reviewState, pixora::ReviewState::Kept);
    QCOMPARE(XmpMetadata::read(items[0].path).state, pixora::ReviewState::Kept);

    QVERIFY(!sessions.finishSession(id));
    QCOMPARE(sessions.activeSession().id, 0);

    OperationRepository history;
    QVERIFY(!history.log(QStringLiteral("test"), QStringLiteral("a"), QStringLiteral("b"), true));
    QCOMPARE(history.count(), 1);
    QCOMPARE(history.recent(1).size(), 1);
}


void TestDatabase::compactProgress()
{
    QTemporaryDir dir;
    auto &store = MetadataStore::instance();
    QVERIFY(!store.initialize(dir.path(), {}));
    PhotoRecord a, b;
    a.id = "a";
    b.id = "b";
    const auto id = store.createSession({a, b}, dir.path(), 0);
    QVERIFY(id > 0);
    QFile snapshot(dir.filePath("state.json"));
    QFile progress(dir.filePath(QStringLiteral("review-progress-%1.json").arg(id)));
    auto read = [](QFile &file) {
        if (!file.open(QIODevice::ReadOnly)) return QByteArray();
        const auto data = file.readAll();
        file.close();
        return data;
    };
    // 模拟升级前只有 state.json、会话没有 revision 的旧版图库。
    auto root = QJsonDocument::fromJson(read(snapshot)).object();
    auto sessions = root.value("sessions").toArray();
    auto legacy = sessions.first().toObject();
    legacy.remove("revision");
    sessions[0] = legacy;
    root.insert("sessions", sessions);
    QVERIFY(snapshot.open(QIODevice::WriteOnly));
    snapshot.write(QJsonDocument(root).toJson());
    snapshot.close();
    QVERIFY(!store.initialize(dir.path(), {}));
    const auto initial = read(snapshot);
    QVERIFY(!store.updateProgress(id, 1));
    QVERIFY(!store.updateItemState(id, a.id, ReviewState::Kept));
    QCOMPARE(read(snapshot), initial);
    const auto delta = read(progress);
    QVERIFY(!delta.isEmpty() && delta.size() < initial.size());
    QVERIFY(!store.initialize(dir.path(), {}));
    QCOMPARE(store.activeSession().currentIndex, 1);
    QCOMPARE(store.sessionStates(id).value(a.id), ReviewState::Kept);

    QVERIFY(progress.open(QIODevice::WriteOnly));
    progress.write(delta.left(delta.size() / 2));
    progress.close();
    QVERIFY(!store.initialize(dir.path(), {}));
    QCOMPARE(store.activeSession().currentIndex, 0);
    QCOMPARE(store.sessionStates(id).value(a.id), ReviewState::Pending);
    QVERIFY(!store.saveQueue(id, {b, a}));
    QVERIFY(progress.open(QIODevice::WriteOnly));
    progress.write(delta);
    progress.close();
    QVERIFY(!store.initialize(dir.path(), {}));
    QCOMPARE(store.sessionStates(id).value(b.id), ReviewState::Pending);
    QVERIFY(!store.updateItemState(id, b.id, ReviewState::Rejected));
    QVERIFY(!store.finishSession(id));
    QVERIFY(!progress.exists());
    QVERIFY(!store.initialize(dir.path(), {}));
    QCOMPARE(store.sessionStates(id).value(b.id), ReviewState::Rejected);
    QVERIFY(store.updateProgress(id, 1));
}
