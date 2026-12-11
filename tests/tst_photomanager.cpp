#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "PhotoLibrary.h"
#include "FilterModel.h"
#include "XmpMetadata.h"

#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QImage>

void TestPhotoManager::initTestCase() {}
void TestPhotoManager::cleanupTestCase() {}

static QVector<pixora::PhotoRecord> seed(const QTemporaryDir &dir, int count)
{
    QVector<pixora::PhotoRecord> items;
    PhotoRepository repo;
    for (int i = 0; i < count; ++i) {
        const QString name = QStringLiteral("pm-%1.jpg").arg(i);
        const QString path = dir.filePath(name);
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::white);
        image.save(path, "JPEG");
        pixora::PhotoRecord p;
        p.id = QStringLiteral("pm-%1").arg(i);
        p.path = path;
        p.fileName = name;
        p.format = QStringLiteral("JPEG");
        p.rating = i % 6;
        p.colorLabel = static_cast<pixora::ColorLabel>(i % 7);
        repo.upsert(p);
        items.push_back(p);
    }
    return items;
}

void TestPhotoManager::ratingPersist()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,3);
    PhotoLibrary lib;
    lib.setPhotos(items);
    QVERIFY(lib.setRatingForRow(0, 5));
    // D1：SQLite 写已移到 QtConcurrent 工作线程，QTRY 等待异步落库完成
    QTRY_COMPARE(PhotoRepository().findById(items[0].id).rating, 5);
    QCOMPARE(lib.data(lib.index(0), PhotoLibrary::RatingRole).toInt(), 5);   // 模型先行，立即可见
}

void TestPhotoManager::pairTargetRating()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    auto items = seed(dir, 1);
    // 故意用不同 basename：同名 JPG/RAW 会共用 <basename>.xmp，读主图时会被 RAW sidecar 覆盖。
    const QString raw = dir.filePath(QStringLiteral("companion-0.ARW"));
    QFile f(raw);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("raw");
    f.close();
    items[0].companionPath = raw;
    items[0].companionFormat = QStringLiteral("ARW");
    PhotoRepository().upsert(items[0]);

    PhotoLibrary lib;
    lib.setPhotos(items);

    // 仅 RAW：星标写 sidecar，主 JPG 的 XMP 不动
    lib.setPairTarget(2);
    QVERIFY(lib.setRatingForRow(0, 5));
    QTRY_COMPARE(XmpMetadata::read(raw).rating, 5);
    QCOMPARE(XmpMetadata::read(items[0].path).rating, 0);

    // 仅 JPG：只写主文件，RAW sidecar 保留上一轮星级
    lib.setPairTarget(1);
    QVERIFY(lib.setRatingForRow(0, 3));
    QTRY_COMPARE(XmpMetadata::read(items[0].path).rating, 3);
    QCOMPARE(XmpMetadata::read(raw).rating, 5);

    // 一起：两边同步
    lib.setPairTarget(0);
    QVERIFY(lib.setRatingForRow(0, 4));
    QTRY_COMPARE(XmpMetadata::read(items[0].path).rating, 4);
    QTRY_COMPARE(XmpMetadata::read(raw).rating, 4);
}

void TestPhotoManager::colorPersist()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,3);
    PhotoLibrary lib;
    lib.setPhotos(items);
    QVERIFY(lib.setColorForRow(1, static_cast<int>(pixora::ColorLabel::Blue)));
    QTRY_COMPARE(static_cast<int>(PhotoRepository().findById(items[1].id).colorLabel),
                 static_cast<int>(pixora::ColorLabel::Blue));
}

void TestPhotoManager::asyncPersistModelFirst()
{
    // D1：applyRating 界面先行（模型立即可见），SQLite 写异步到达
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,2);
    PhotoLibrary lib;
    lib.setPhotos(items);

    QVERIFY(lib.setRatingForRow(0, 4));
    // 模型值立即可见（不等磁盘）
    QCOMPARE(lib.data(lib.index(0), PhotoLibrary::RatingRole).toInt(), 4);
    // 工作线程落库完成（QTRY 等待异步写）
    QTRY_COMPARE(PhotoRepository().findById(items[0].id).rating, 4);
}

void TestPhotoManager::combinedFilter()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,20);
    PhotoLibrary lib;
    lib.setPhotos(items);
    FilterModel filter;
    filter.setSourceModel(&lib);

    filter.setMinRating(4);
    QVERIFY(filter.rowCount() > 0);
    for (int i = 0; i < filter.rowCount(); ++i) {
        const QModelIndex s = filter.mapToSource(filter.index(i, 0));
        QVERIFY(lib.data(s, PhotoLibrary::RatingRole).toInt() >= 4);
    }

    filter.setColorLabel(static_cast<int>(pixora::ColorLabel::Green));
    QVERIFY(filter.rowCount() >= 0);
    const int afterCombo = filter.rowCount();
    filter.clear();
    QCOMPARE(filter.rowCount(), 20);
    QVERIFY(afterCombo <= 20);
}

void TestPhotoManager::selection()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,6);
    PhotoLibrary lib;
    lib.setPhotos(items);

    lib.toggleSelection(0);
    lib.toggleSelection(3);
    QCOMPARE(lib.selectedIds().size(), 2);

    lib.selectAll();
    QCOMPARE(lib.selectedIds().size(), 6);
    lib.clearSelection();
    QCOMPARE(lib.selectedIds().size(), 0);
}


void TestPhotoManager::multiRatingFilter()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,12);   // rating = i % 6 → 0..5 各两张
    PhotoLibrary lib;
    lib.setPhotos(items);
    FilterModel filter;
    filter.setSourceModel(&lib);

    // 选 3 星与 5 星：两档都要在（这是「选多种星级只导出一档」的回归锁）
    filter.setRatings({ 3, 5 });
    QCOMPARE(filter.rowCount(), 4);
    for (int r = 0; r < filter.rowCount(); ++r) {
        const int rating = lib.data(filter.mapToSource(filter.index(r, 0)),
                                    PhotoLibrary::RatingRole).toInt();
        QVERIFY(rating == 3 || rating == 5);
    }

    // 再加「未评级」
    filter.toggleRating(0);
    QCOMPARE(filter.rowCount(), 6);

    // 取消一档
    filter.toggleRating(3);
    QCOMPARE(filter.rowCount(), 4);

    // 清空
    filter.clear();
    QCOMPARE(filter.rowCount(), 12);
    QVERIFY(!filter.active());
}

void TestPhotoManager::multiColorFilter()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,14);   // colorLabel = i % 7
    PhotoLibrary lib;
    lib.setPhotos(items);
    FilterModel filter;
    filter.setSourceModel(&lib);

    filter.setColorLabels({ 1, 2 });
    QCOMPARE(filter.rowCount(), 4);
    for (int r = 0; r < filter.rowCount(); ++r) {
        const int color = lib.data(filter.mapToSource(filter.index(r, 0)),
                                   PhotoLibrary::ColorRole).toInt();
        QVERIFY(color == 1 || color == 2);
    }
    filter.toggleColorLabel(3);
    QCOMPARE(filter.rowCount(), 6);
    filter.clear();
    QCOMPARE(filter.rowCount(), 14);
}

void TestPhotoManager::ratingSetAndMinRatingExclusive()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(dir,12);
    PhotoLibrary lib;
    lib.setPhotos(items);
    FilterModel filter;
    filter.setSourceModel(&lib);

    filter.setRatings({ 5 });
    QCOMPARE(filter.rowCount(), 2);
    // 切回「最低星级」语义时，精确集合必须被清掉，否则两个条件叠加会互相抵消
    filter.setMinRating(4);
    QCOMPARE(filter.rowCount(), 4);          // rating >= 4
    QVERIFY(filter.ratings().isEmpty());
    filter.setRatings({ 1 });
    QCOMPARE(filter.minRating(), 0);
    QCOMPARE(filter.rowCount(), 2);
}

#include "tst_photomanager.moc"
using namespace pixora;
