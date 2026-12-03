#include <QTest>
#include "TestClasses.h"
#include "PixoraTypes.h"
#include <QVector>

using namespace pixora;

namespace {

PhotoRecord makePhoto(const QString &dir, const QString &baseName,
                      const QString &suffix)
{
    PhotoRecord p;
    p.path = dir + "/" + baseName + "." + suffix;
    p.fileName = baseName + "." + suffix;
    // 与 FileScanner::extensionFormat 保持一致：jpg/jpeg 统一为 JPEG
    const QString s = suffix.toLower();
    p.format = (s == "jpg" || s == "jpeg") ? QStringLiteral("JPEG") : suffix.toUpper();
    return p;
}

} // namespace

// 协同处理（applyPairing）单元测试
void TestPairProcessing::pairsJpegWithRaw()
{
    QVector<PhotoRecord> photos;
    photos << makePhoto("/p", "IMG_001", "jpg")
           << makePhoto("/p", "IMG_001", "dng")
           << makePhoto("/p", "IMG_002", "jpg");

    applyPairing(photos);

    // RAW 被吸收进 JPEG 记录，列表只显示一张
    QCOMPARE(photos.size(), 2);
    const PhotoRecord &jpeg = photos.first();
    QCOMPARE(jpeg.fileName, QString("IMG_001.jpg"));
    QCOMPARE(jpeg.companionPath, QString("/p/IMG_001.dng"));
    QCOMPARE(jpeg.companionFormat, QString("DNG"));
}

void TestPairProcessing::unpairedRawStaysVisible()
{
    QVector<PhotoRecord> photos;
    photos << makePhoto("/p", "IMG_003", "cr3");   // 没有同名 JPG

    applyPairing(photos);

    // 无伴生的 RAW 保持可见（带角标），不配对也不隐藏
    QCOMPARE(photos.size(), 1);
    QVERIFY(photos.first().companionPath.isEmpty());
    QCOMPARE(photos.first().format, QString("CR3"));
}

void TestPairProcessing::caseInsensitiveMatch()
{
    QVector<PhotoRecord> photos;
    photos << makePhoto("/p", "img_004", "JPEG")
           << makePhoto("/p", "IMG_004", "NEF");

    applyPairing(photos);

    // 大小写不同的同名文件也应配对
    QCOMPARE(photos.size(), 1);
    QCOMPARE(photos.first().companionFormat, QString("NEF"));
}

void TestPairProcessing::rawWithoutJpegKeepsBadge()
{
    QVERIFY(isRawFormat(QStringLiteral("dng")));
    QVERIFY(isRawFormat(QStringLiteral("CR3")));
    QVERIFY(isRawFormat(QStringLiteral("arw")));
    QVERIFY(!isRawFormat(QStringLiteral("JPEG")));
    QVERIFY(!isRawFormat(QStringLiteral("png")));
    QVERIFY(!isRawFormat(QStringLiteral("")));
}

void TestPairProcessing::pairingIdempotent()
{
    QVector<PhotoRecord> photos;
    photos << makePhoto("/p", "IMG_005", "jpg")
           << makePhoto("/p", "IMG_005", "dng");

    applyPairing(photos);
    QCOMPARE(photos.size(), 1);

    // 对已配对的结果重复应用：不再变化
    QVector<PhotoRecord> again = photos;
    applyPairing(again);
    QCOMPARE(again.size(), 1);
    QCOMPARE(again.first().companionPath, QString("/p/IMG_005.dng"));
}

#include "tst_pairprocessing.moc"
