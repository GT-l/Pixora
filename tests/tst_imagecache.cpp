#include "TestClasses.h"
#include "ImageCache.h"
#include "PreviewImageProvider.h"
#include "RawMetadata.h"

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

void TestImageCache::rafPreviewWithExifThumbnail()
{
    // 回归 v1.5.5：富士 RAF 的预览 JPEG 在 APP1(Exif) 段里嵌着一张完整的 EXIF 缩略图。
    // 旧实现裸扫 FFD9 求段边界，会在缩略图的 EOI 处误判主图结束，把段截断在 APP1 中间，
    // 结果 RAF「完全无法解析」——而文件本身完全正常。
    QTemporaryDir dir;

    const auto makeJpeg = [](int w, int h, int quality) {
        QImage img(w, h, QImage::Format_RGB32);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x)
                img.setPixel(x, y, qRgb((x * 7 + y * 13) % 256,
                                        (x * 29 + y * 3) % 256,
                                        (x * 11 + y * 17) % 256));
        }
        QByteArray out;
        QBuffer buffer(&out);
        buffer.open(QIODevice::WriteOnly);
        img.save(&buffer, "JPG", quality);
        return out;
    };

    const QByteArray thumb = makeJpeg(160, 120, 80);
    QByteArray preview = makeJpeg(480, 320, 92);
    QVERIFY(preview.startsWith(QByteArray::fromHex("ffd8ff")));

    // 把缩略图塞进 APP1(Exif) 段：真实文件里 EXIF IFD 指向它，字节层面就是一段完整 JPEG
    QByteArray app1Payload = QByteArray("Exif\0\0", 6) + thumb;
    QByteArray app1 = QByteArray::fromHex("ffe1");
    const int app1Len = app1Payload.size() + 2;
    app1.append(char((app1Len >> 8) & 0xFF));
    app1.append(char(app1Len & 0xFF));
    app1.append(app1Payload);

    int insertAt = 2;
    if (quint8(preview[2]) == 0xFF && quint8(preview[3]) == 0xE0) {   // 跳过已有 APP0(JFIF)
        const int app0Len = (quint8(preview[4]) << 8) | quint8(preview[5]);
        insertAt = 2 + 2 + app0Len;
    }
    preview.insert(insertAt, app1);

    QByteArray header(100, '\0');
    header.replace(0, 16, "FUJIFILMCCD-RAW ");
    header.replace(16, 4, "0201");
    header.replace(20, 8, "X-T5    ");
    const qint64 jpegOffset = 100;
    // RAF 头里的偏移/长度按 dcraw 的全局小端读取（部分文档写大端，
    // 实现里两种都试并用 JPEG SOI 校验，本测试同时覆盖两种写法）
    const auto putLe32 = [](QByteArray &b, int off, qint64 v) {
        b[off] = char(v & 0xFF);
        b[off + 1] = char((v >> 8) & 0xFF);
        b[off + 2] = char((v >> 16) & 0xFF);
        b[off + 3] = char((v >> 24) & 0xFF);
    };
    putLe32(header, 84, jpegOffset);                  // 预览 JPEG 偏移
    putLe32(header, 88, preview.size());              // 预览 JPEG 长度
    putLe32(header, 92, jpegOffset + preview.size()); // CFA 偏移
    putLe32(header, 96, 4096);                        // CFA 长度

    const QString path = dir.path() + QStringLiteral("/DSCF0001.RAF");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(header);
    file.write(preview);
    file.write(QByteArray(4096, '\x2A'));   // 模拟 CFA 数据
    file.close();

    // 头里声明的预览段必须被正确解析出来
    const QPair<qint64, qint64> range = RawMetadata::rafPreviewRange(path);
    QCOMPARE(range.first, jpegOffset);
    QCOMPARE(range.second, qint64(preview.size()));

    // 大端写法的变体：实现必须同样能识别（字节序不能硬编码）
    QByteArray beHeader = header;
    const auto putBe32 = [](QByteArray &b, int off, qint64 v) {
        b[off] = char((v >> 24) & 0xFF);
        b[off + 1] = char((v >> 16) & 0xFF);
        b[off + 2] = char((v >> 8) & 0xFF);
        b[off + 3] = char(v & 0xFF);
    };
    putBe32(beHeader, 84, jpegOffset);
    putBe32(beHeader, 88, preview.size());
    const QString bePath = dir.path() + QStringLiteral("/BE0001.RAF");
    QFile beFile(bePath);
    QVERIFY(beFile.open(QIODevice::WriteOnly));
    beFile.write(beHeader);
    beFile.write(preview);
    beFile.write(QByteArray(4096, '\x2A'));
    beFile.close();
    const QPair<qint64, qint64> beRange = RawMetadata::rafPreviewRange(bePath);
    QCOMPARE(beRange.first, jpegOffset);
    QCOMPARE(beRange.second, qint64(preview.size()));

    // 扫描出的段长度必须覆盖整张预览图（截断在 EXIF 缩略图处就会明显更短）
    const QSize quick = RawMetadata::quickInfo(path).pixelSize;
    QCOMPARE(quick, QSize(480, 320));

    PhotoRecord p;
    p.id = QStringLiteral("raf-1");
    p.path = path;
    p.fileName = QStringLiteral("DSCF0001.RAF");
    p.format = QStringLiteral("RAF");

    ImageCache cache;
    cache.configure(dir.path() + QStringLiteral("/cache"));
    QSignalSpy spy(&cache, &ImageCache::imageReady);
    QSignalSpy failSpy(&cache, &ImageCache::imageFailed);
    cache.requestThumbnail(p, QSize(240, 240));
    QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty() || !failSpy.isEmpty(), 5000);
    QVERIFY2(failSpy.isEmpty(), "RAF 缩略图不应失败");
    const QImage decoded = qvariant_cast<QImage>(spy.first().at(1));
    QVERIFY(!decoded.isNull());
    // 480×320 限宽 240 → 240×160；若误用内嵌缩略图会得到 160×120
    QCOMPARE(decoded.size(), QSize(240, 160));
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

using namespace pixora;

void TestImageCache::cacheUpgradeAndEviction()
{
    QTemporaryDir dir;
    PhotoRecord photo;
    photo.id = "portrait";
    photo.path = dir.filePath("portrait.png");
    QImage source(64, 640, QImage::Format_RGB32);
    source.fill(Qt::green);
    QVERIFY(source.save(photo.path));
    ImageCache cache;
    cache.configure(dir.filePath("cache"), 16, 1);
    QVERIFY(cache.thumbnailPath("../portrait").isEmpty());
    QFile original(cache.previewDiskPath("family-photo"));
    QVERIFY(original.open(QIODevice::WriteOnly));
    QVERIFY(original.resize(1300000));
    original.close();
    QFile old(cache.previewDiskPath(QString(40, 'a')));
    QVERIFY(old.open(QIODevice::WriteOnly));
    QVERIFY(old.resize(1200000));
    QVERIFY(old.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime));
    old.close();
    QSignalSpy ready(&cache, &ImageCache::imageReady);
    cache.requestThumbnail(photo, {96, 96});
    cache.requestThumbnail(photo, {64, 64});
    QCOMPARE(cache.pendingTasks(), 1);
    cache.cancelPending();
    QCOMPARE(cache.pendingTasks(), 0);
    cache.requestThumbnail(photo, {96, 96});
    QTRY_COMPARE(ready.size(), 1);
    QCOMPARE(cache.cachedThumbnail(photo.id).height(), 96);
    QVERIFY(!old.exists());
    QCOMPARE(original.size(), 1300000);
#ifdef Q_OS_UNIX
    const QString unsafe = dir.filePath("unsafe");
    QVERIFY(QDir().mkpath(unsafe));
    QVERIFY(QFile::link(dir.path(), unsafe + "/thumbs-v2"));
    ImageCache linked;
    linked.configure(unsafe, 16, 1);
    QVERIFY(linked.thumbnailPath(photo.id).isEmpty());
#endif
    QVERIFY(QFile::exists(photo.path));
    cache.requestThumbnail(photo, {256, 256});
    QTRY_COMPARE(ready.size(), 2);
    QCOMPARE(cache.cachedThumbnail(photo.id).height(), 256);
    QCOMPARE(cache.pendingTasks(), 0);
    QFile bad(cache.thumbnailPath(photo.id));
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write("broken");
    bad.close();
    cache.requestThumbnail(photo, {96, 96});
    QCOMPARE(ready.size(), 3);
    cache.configure(dir.filePath("cache"), 16, 1);
    cache.requestThumbnail(photo, {128, 128});
    QTRY_COMPARE(ready.size(), 4);
    QCOMPARE(QImage(bad.fileName()).height(), 128);
}

void TestImageCache::providerWithoutDisk()
{
    QTemporaryDir dir;
    PhotoRecord photo;
    photo.id = "sample";
    photo.path = dir.filePath("sample.jpg");
    QImage source(800, 400, QImage::Format_RGB32);
    source.fill(Qt::blue);
    QVERIFY(source.save(photo.path));
    ImageCache cache;
    cache.configure({}, 16, 0);
    cache.requestPreview(photo);
    cache.requestThumbnail(photo, {320, 320});
    QTRY_COMPARE(cache.pendingTasks(), 0);
    PreviewImageProvider provider(&cache);
    QSize full;
    QCOMPARE(provider.requestImage("thumb/sample?t=123", &full, {96, 96}).size(), QSize(96, 48));
    QCOMPARE(full, QSize(320, 160));
    QCOMPARE(provider.requestImage("sample?t=1", &full, {}).size(), source.size());
    QCOMPARE(cache.diskCount(), 0);
}
