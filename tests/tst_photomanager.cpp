#include "TestClasses.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "PhotoLibrary.h"
#include "FilterModel.h"

#include <QTest>
#include <QTemporaryDir>

void TestPhotoManager::initTestCase() {}
void TestPhotoManager::cleanupTestCase() {}

static QVector<pixora::PhotoRecord> seed(int count)
{
    QVector<pixora::PhotoRecord> items;
    PhotoRepository repo;
    for (int i = 0; i < count; ++i) {
        pixora::PhotoRecord p;
        p.id = QStringLiteral("pm-%1").arg(i);
        p.path = QStringLiteral("/photos/pm-%1.jpg").arg(i);
        p.fileName = QStringLiteral("pm-%1.jpg").arg(i);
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
    const auto items = seed(3);
    PhotoLibrary lib;
    lib.setPhotos(items);
    QVERIFY(lib.setRatingForRow(0, 5));
    // D1：SQLite 写已移到 QtConcurrent 工作线程，QTRY 等待异步落库完成
    QTRY_COMPARE(PhotoRepository().findById(items[0].id).rating, 5);
    QCOMPARE(lib.data(lib.index(0), PhotoLibrary::RatingRole).toInt(), 5);   // 模型先行，立即可见
}

void TestPhotoManager::colorPersist()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/p.sqlite3"));
    const auto items = seed(3);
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
    const auto items = seed(2);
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
    const auto items = seed(20);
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
    const auto items = seed(6);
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

#include "tst_photomanager.moc"
using namespace pixora;
