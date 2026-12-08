#include "TestClasses.h"
#include "ImageCache.h"

#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QBuffer>
#include <QFile>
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

void TestImageCache::previewCacheHit()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/big.png");
    QImage source(1200, 900, QImage::Format_RGB32);
    source.fill(QColor(QStringLiteral("#2255AA")));
    QVERIFY(source.save(path));

    pixora::PhotoRecord p;
    p.id = QStringLiteral("preview-1");
    p.path = path;
    p.fileName = QStringLiteral("big.png");

    pixora::ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy spy(&cache, &pixora::ImageCache::imageReady);
    cache.requestPreview(p);
    QTRY_VERIFY(!spy.isEmpty());
    QVERIFY(!cache.previewFor(p.id).isNull());          // 已进入缓存

    // 二次请求：同步命中，不触发新的解码任务
    spy.clear();
    cache.requestPreview(p);
    QCOMPARE(spy.count(), 1);
}

void TestImageCache::previewSurvivesRestart()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/persist.png");
    QImage source(300, 200, QImage::Format_RGB32);
    source.fill(Qt::darkCyan);
    QVERIFY(source.save(path));

    pixora::PhotoRecord p;
    p.id = QStringLiteral("preview-2");
    p.path = path;

    {
        pixora::ImageCache first;
        first.configure(dir.path() + QStringLiteral("/cache"));
        QSignalSpy spy(&first, &pixora::ImageCache::imageReady);
        first.requestPreview(p);
        QTRY_VERIFY(!spy.isEmpty());
        QVERIFY(QFile::exists(first.previewDiskPath(p.id)));
    }

    // 新实例（模拟重启）：磁盘预览缓存直接可用
    pixora::ImageCache second;
    second.configure(dir.path() + QStringLiteral("/cache"));
    QVERIFY(!second.previewFor(p.id).isNull());
}

void TestImageCache::rawEmbeddedJpeg()
{
    QTemporaryDir dir;
    // 构造「容器 + 内嵌 JPEG」的伪 RAW 文件（模拟 CR3/NEF 等结构）
    QImage preview(400, 300, QImage::Format_RGB32);
    // 加噪点让 JPEG 体积接近真实内嵌预览（纯色会被压缩到 2KB 以下）
    for (int y = 0; y < preview.height(); ++y) {
        for (int x = 0; x < preview.width(); ++x)
            preview.setPixel(x, y, qRgb((x * 7 + y * 13) % 256,
                                        (x * 29 + y * 3) % 256,
                                        (x * 11 + y * 17) % 256));
    }
    QByteArray jpeg;
    {
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(preview.save(&buffer, "JPG", 90));
    }
    QVERIFY(jpeg.size() > 4096);

    const QString path = dir.path() + QStringLiteral("/IMG_9001.cr3");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(2048, '#'));   // 伪 RAW 文件头
    file.write(jpeg);
    file.write(QByteArray(1024, '#'));   // 尾部数据
    file.close();

    pixora::PhotoRecord p;
    p.id = QStringLiteral("raw-1");
    p.path = path;
    p.format = QStringLiteral("CR3");

    pixora::ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy spy(&cache, &pixora::ImageCache::imageReady);
    cache.requestThumbnail(p, QSize(200, 200));
    QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(), 5000);
    const QImage decoded = qvariant_cast<QImage>(spy.first().at(1));
    QVERIFY(!decoded.isNull());
    QCOMPARE(decoded.size(), QSize(200, 150));
}


void TestImageCache::rawThumbnailFallsBackToLargerSegment()
{
    // 回归 v1.5.3：微信转码过的 RAW 内嵌 JPEG 段全部 <48KB，
    // 旧版缩略图选段退回「最小段」，若该段损坏就永久黑屏，而预览走最大段正常。
    // 本测试构造「损坏小段在前 + 有效大段在后」，验证缩略图逐个候选解码成功。
    QTemporaryDir dir;

    QImage preview(300, 220, QImage::Format_RGB32);
    for (int y = 0; y < preview.height(); ++y) {
        for (int x = 0; x < preview.width(); ++x)
            preview.setPixel(x, y, qRgb((x * 5 + y * 11) % 256,
                                        (x * 17 + y * 7) % 256,
                                        (x * 3 + y * 23) % 256));
    }
    QByteArray goodJpeg;
    {
        QBuffer buffer(&goodJpeg);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(preview.save(&buffer, "JPG", 90));
    }

    // 损坏小段：有 SOI/EOI 标记但中间是垃圾数据（长度 <48KB）
    QByteArray badSegment;
    badSegment.append(QByteArray::fromHex("ffd8"));
    badSegment.append(QByteArray(2048, char(0x7F)));
    badSegment.append(QByteArray::fromHex("ffd9"));

    const QString path = dir.path() + QStringLiteral("/wechat.arw");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(1024, '#'));   // 伪 RAW 头
    file.write(badSegment);              // 小段（旧版会选它并失败）
    file.write(QByteArray(512, '#'));    // 段间噪声
    file.write(goodJpeg);                // 有效大段
    file.write(QByteArray(512, '#'));    // 尾部
    file.close();

    PhotoRecord p;
    p.id = QStringLiteral("raw-wechat");
    p.path = path;
    p.format = QStringLiteral("ARW");

    ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy spy(&cache, &ImageCache::imageReady);
    QSignalSpy failSpy(&cache, &ImageCache::imageFailed);
    cache.requestThumbnail(p, QSize(160, 160));
    QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(), 5000);
    QCOMPARE(failSpy.count(), 0);
    const QImage decoded = qvariant_cast<QImage>(spy.first().at(1));
    QVERIFY(!decoded.isNull());
    QVERIFY(decoded.width() <= 160);
}

void TestImageCache::thumbnailFailureClearsPending()
{
    // 回归 v1.4.9 的核心 bug：onFailed 曾硬编码 "full:"+id 校验 generation，
    // 缩略图（裸 id key）失败时校验失败 → pending 永久残留 + imageFailed 丢失。
    //
    // 用「不存在的路径」触发 ImageDecodeTask 失败：任务在 exists() 检查处即失败，
    // 完全不进入 QImageReader/libpng。切勿用「有 PNG 签名但内容损坏」的文件——
    // libpng 的 bad header 错误处理在 CI 环境下会直接 abort 测试进程（本地可能仅打日志），
    // 导致 ctest 崩溃且 0 个结果文件（v1.4.9 首轮 CI 就是这样失败的）。
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/does-not-exist.png");

    PhotoRecord p;
    p.id = QStringLiteral("broken-1");
    p.path = path;
    p.fileName = QStringLiteral("broken.png");
    p.format = QStringLiteral("PNG");

    ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy failSpy(&cache, &ImageCache::imageFailed);
    cache.requestThumbnail(p, QSize(64, 64));
    QTRY_VERIFY_WITH_TIMEOUT(!failSpy.isEmpty(), 5000);
    QCOMPARE(failSpy.first().at(0).toString(), p.id);
    // 关键：失败后 pending 必须归零，否则这张照片永不重试、UI 永远「无法解析」
    QCOMPARE(cache.pendingTasks(), 0);
}

#include "tst_imagecache.moc"
using namespace pixora;
