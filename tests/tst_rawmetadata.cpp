#include <QTest>
#include "TestClasses.h"
#include "RawMetadata.h"

#include <QBuffer>
#include <QImage>
#include <QTemporaryDir>

using namespace pixora;

// 构造最小合法小端 TIFF：IFD0 仅含 Orientation / ImageWidth / ImageLength
static QByteArray buildTiff(int orientation, int width, int height, int widthType)
{
    QByteArray d;
    d += QByteArray("II", 2);
    d += char(0x2A); d += char(0x00);                    // TIFF magic 42（小端）
    d += char(0x08); d += char(0x00); d += char(0x00); d += char(0x00); // IFD0 @ 8
    d += char(0x03); d += char(0x00);                    // 3 个 entry
    const auto entry = [](quint16 tag, quint16 type, quint32 value, quint32 extra) {
        QByteArray e;
        e += char(tag & 0xFF); e += char((tag >> 8) & 0xFF);
        e += char(type & 0xFF); e += char((type >> 8) & 0xFF);
        e += char(0x01); e += char(0x00); e += char(0x00); e += char(0x00); // count=1
        // SHORT 存在 value 字段前 2 字节；LONG 占满 4 字节
        if (type == 3) {
            e += char(value & 0xFF); e += char((value >> 8) & 0xFF);
            e += char(0x00); e += char(0x00);
        } else {
            e += char(value & 0xFF); e += char((value >> 8) & 0xFF);
            e += char((value >> 16) & 0xFF); e += char((value >> 24) & 0xFF);
        }
        Q_UNUSED(extra)
        return e;
    };
    d += entry(0x0112, 3, static_cast<quint32>(orientation), 0);          // Orientation
    d += entry(0x0100, static_cast<quint16>(widthType),
               static_cast<quint32>(width), 0);                            // ImageWidth
    d += entry(0x0101, 4, static_cast<quint32>(height), 0);                // ImageLength
    d += char(0x00); d += char(0x00); d += char(0x00); d += char(0x00);    // 无下一 IFD
    return d;
}

// RawMetadata：TIFF 系 RAW 方向/尺寸解析 + 内嵌 JPEG SOF 兜底 + 方向变换

void TestRawMetadata::tiffOrientationAndSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("sample.nef");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    // 方向 6（顺时针 90°）、宽 4000、高 3000 → 显示宽高应交换为 3000×4000
    f.write(buildTiff(6, 4000, 3000, 3));
    f.close();

    const RawMetadata::QuickInfo info = RawMetadata::quickInfo(path);
    QCOMPARE(info.orientation, 6);
    QVERIFY(info.pixelSize.isValid());
    QCOMPARE(info.pixelSize.width(), 4000);
    QCOMPARE(info.pixelSize.height(), 3000);
    QVERIFY(RawMetadata::orientationSwapsDimensions(info.orientation));
    QCOMPARE(RawMetadata::orientation(path), 6);
}

void TestRawMetadata::jpegSofFallback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // 非 TIFF 容器（模拟 RAF / CR3 无 Exif 块）：尺寸取内嵌 JPEG 的 SOF
    QImage img(320, 200, QImage::Format_RGB32);
    img.fill(Qt::red);
    QByteArray jpeg;
    QBuffer buf(&jpeg);
    QVERIFY(buf.open(QIODevice::WriteOnly));
    QVERIFY(img.save(&buf, "JPEG"));
    buf.close();

    const QString path = dir.filePath("sample.raf");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("FUJIFILMCCD-RAW-GARBAGE-HEADER", 28);
    f.write(jpeg);
    f.write(QByteArray(64, '\x00'));
    f.close();

    const RawMetadata::QuickInfo info = RawMetadata::quickInfo(path);
    QVERIFY(info.pixelSize.isValid());
    QCOMPARE(info.pixelSize.width(), 320);
    QCOMPARE(info.pixelSize.height(), 200);
    QCOMPARE(info.orientation, 1);   // 无 EXIF 块：方向保持默认
}

void TestRawMetadata::orientationSwap()
{
    QVERIFY(!RawMetadata::orientationSwapsDimensions(1));
    QVERIFY(!RawMetadata::orientationSwapsDimensions(4));
    QVERIFY(RawMetadata::orientationSwapsDimensions(5));
    QVERIFY(RawMetadata::orientationSwapsDimensions(6));
    QVERIFY(RawMetadata::orientationSwapsDimensions(7));
    QVERIFY(RawMetadata::orientationSwapsDimensions(8));
}

void TestRawMetadata::applyOrientationRotates()
{
    QImage img(200, 100, QImage::Format_RGB32);
    img.fill(Qt::blue);

    const QImage rotated = RawMetadata::applyOrientation(img, 6);
    QCOMPARE(rotated.width(), 100);
    QCOMPARE(rotated.height(), 200);

    const QImage mirrored = RawMetadata::applyOrientation(img, 2);
    QCOMPARE(mirrored.width(), 200);
    QCOMPARE(mirrored.height(), 100);

    // 方向 1 不变
    const QImage same = RawMetadata::applyOrientation(img, 1);
    QCOMPARE(same.width(), 200);
    QCOMPARE(same.height(), 100);
}

void TestRawMetadata::rawSuffix()
{
    QVERIFY(RawMetadata::isRawSuffix("DNG"));
    QVERIFY(RawMetadata::isRawSuffix("cr3"));
    QVERIFY(RawMetadata::isRawSuffix("RAF"));
    QVERIFY(!RawMetadata::isRawSuffix("jpg"));
    QVERIFY(!RawMetadata::isRawSuffix("png"));
}

#include "tst_rawmetadata.moc"
