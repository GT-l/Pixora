#include "TestClasses.h"
#include "ImageCache.h"

#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QImage>

void TestImageCache::initTestCase() {}
void TestImageCache::cleanupTestCase() {}

void TestImageCache::decodePng()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/sample.png");
    QImage source(80, 60, QImage::Format_RGB32);
    source.fill(QColor(QStringLiteral("#3366CC")));
    QVERIFY(source.save(path));

    pixora::PhotoRecord p;
    p.id = QStringLiteral("img-1");
    p.path = path;
    p.fileName = QStringLiteral("sample.png");

    pixora::ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy spy(&cache, &pixora::ImageCache::imageReady);
    cache.requestThumbnail(p, QSize(64, 64));
    QTRY_VERIFY(!spy.isEmpty());
    QCOMPARE(spy.first().at(0).toString(), p.id);
    const QImage decoded = qvariant_cast<QImage>(spy.first().at(1));
    QVERIFY(!decoded.isNull());
    QVERIFY(decoded.width() <= 64);
}

void TestImageCache::memoryCache()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/m.png");
    QImage source(40, 40, QImage::Format_RGB32);
    source.fill(Qt::red);
    source.save(path);

    pixora::PhotoRecord p;
    p.id = QStringLiteral("mem-1");
    p.path = path;

    pixora::ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"), 16, 8);
    QSignalSpy spy(&cache, &pixora::ImageCache::imageReady);
    cache.requestThumbnail(p, QSize(40, 40));
    QTRY_VERIFY(!spy.isEmpty());
    QVERIFY(cache.memoryBytes() > 0);

    spy.clear();
    cache.requestThumbnail(p, QSize(40, 40));
    QTRY_VERIFY(!spy.isEmpty());   // 第二次应命中缓存（内存或磁盘）
}

void TestImageCache::diskCache()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/d.png");
    QImage source(50, 30, QImage::Format_RGB32);
    source.fill(Qt::green);
    source.save(path);

    pixora::PhotoRecord p;
    p.id = QStringLiteral("disk-1");
    p.path = path;

    pixora::ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"), 1, 16);
    QSignalSpy spy(&cache, &pixora::ImageCache::imageReady);
    cache.requestThumbnail(p, QSize(50, 50));
    QTRY_VERIFY(!spy.isEmpty());
    QTRY_VERIFY(cache.diskCount() >= 1);
    QVERIFY(QFile::exists(cache.thumbnailPath(p.id)));
}

#include "tst_imagecache.moc"
using namespace pixora;
