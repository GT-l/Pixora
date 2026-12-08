#include <QTest>
#include "TestClasses.h"
#include "ExifReader.h"

#include <QByteArray>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace pixora;

namespace {

// 构造最小 JPEG + APP1 Exif 段（小端 TIFF）：Make/Model/Lens 均为 NUL 结尾 ASCII，
// GPS 纬度参考 "S\0" 为 count<=4 的内联 ASCII——覆盖 v1.4.4 实测的两个坑。
QByteArray buildJpegWithExif()
{
    QByteArray tiff;
    const auto u16 = [&tiff](quint16 v) {
        tiff.append(char(v & 0xFF));
        tiff.append(char((v >> 8) & 0xFF));
    };
    const auto u32 = [&tiff](quint32 v) {
        for (int i = 0; i < 4; ++i) tiff.append(char((v >> (8 * i)) & 0xFF));
    };
    const auto patch32 = [&tiff](int pos, quint32 v) {
        for (int i = 0; i < 4; ++i) tiff[pos + i] = char((v >> (8 * i)) & 0xFF);
    };
    const auto entry = [&](quint16 tag, quint16 type, quint32 count, quint32 valueOrOffset) {
        u16(tag); u16(type); u32(count); u32(valueOrOffset);
    };

    tiff.append("II", 2);
    u16(42);
    u32(8);                                     // IFD0 @ 8

    u16(4);                                     // IFD0：4 个 entry
    const int makeEntry = tiff.size();          entry(0x010F, 2, 5, 0);   // Make "SONY\0"
    const int modelEntry = tiff.size();         entry(0x0110, 2, 10, 0);  // Model "ILCE-7CM2\0"
    const int exifPtrEntry = tiff.size();       entry(0x8769, 4, 1, 0);   // ExifIFD 指针
    const int gpsPtrEntry = tiff.size();        entry(0x8825, 4, 1, 0);   // GPSIFD 指针
    u32(0);                                     // 无下一个 IFD

    const int makeOff = tiff.size(); tiff.append("SONY\0", 5);
    const int modelOff = tiff.size(); tiff.append("ILCE-7CM2\0", 10);
    patch32(makeEntry + 8, quint32(makeOff));
    patch32(modelEntry + 8, quint32(modelOff));

    const int exifOff = tiff.size();
    patch32(exifPtrEntry + 8, quint32(exifOff));
    u16(1);                                     // ExifIFD：1 个 entry
    const QByteArray lens("FE 20-70mm F4 G\0", 16);
    const int lensEntry = tiff.size();          entry(0xA434, 2, quint32(lens.size()), 0);
    u32(0);
    const int lensOff = tiff.size(); tiff.append(lens);
    patch32(lensEntry + 8, quint32(lensOff));

    const int gpsOff = tiff.size();
    patch32(gpsPtrEntry + 8, quint32(gpsOff));
    u16(2);                                     // GPSIFD：2 个 entry
    // LatRef "S\0"：count=2，值内联在 value 字段（'S' + 3 个填充 0）
    entry(0x0001, 2, 2, 0x53);
    const int latEntry = tiff.size();           entry(0x0002, 5, 3, 0);   // 纬度 39°54′0″
    u32(0);
    const int latOff = tiff.size();
    u32(39); u32(1); u32(54); u32(1); u32(0); u32(1);
    patch32(latEntry + 8, quint32(latOff));

    QByteArray jpeg;
    jpeg.append(char(0xFF)); jpeg.append(char(0xD8));                     // SOI
    jpeg.append(char(0xFF)); jpeg.append(char(0xE1));                     // APP1
    const int payload = 6 + tiff.size();
    jpeg.append(char((payload + 2) >> 8)); jpeg.append(char((payload + 2) & 0xFF));
    jpeg.append("Exif\0\0", 6);
    jpeg.append(tiff);
    jpeg.append(char(0xFF)); jpeg.append(char(0xD9));                     // EOI
    return jpeg;
}

} // namespace

void TestExifReader::asciiNoTrailingNul()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("exif.jpg");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(buildJpegWithExif()), qint64(buildJpegWithExif().size()));
    f.close();

    const ExifReader::Data d = ExifReader::read(path);
    QCOMPARE(d.cameraMake, QStringLiteral("SONY"));
    QCOMPARE(d.cameraModel, QStringLiteral("ILCE-7CM2"));
    QCOMPARE(d.lensModel, QStringLiteral("FE 20-70mm F4 G"));
    // QString::trimmed() 不去除 '\0'：显式断言三个字段都不含控制字符
    for (const QString &s : {d.cameraMake, d.cameraModel, d.lensModel}) {
        QVERIFY2(!s.contains(QChar('\0')), "ASCII 尾部 NUL 未去除，UI 会显示方块乱码");
    }
    const QJsonObject json = d.toJson();
    QCOMPARE(json.value(QStringLiteral("cameraMake")).toString(), QStringLiteral("SONY"));
    QVERIFY(!json.value(QStringLiteral("cameraModel")).toString().contains(QChar('\0')));
}

void TestExifReader::inlineAsciiGpsRef()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("gps.jpg");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    const QByteArray jpeg = buildJpegWithExif();
    f.write(jpeg);
    f.close();

    const ExifReader::Data d = ExifReader::read(path);
    QVERIFY(d.hasGps);
    // LatRef "S" 必须被识别，纬度取负；旧实现把 'S'+0+0+0 当偏移 → 读不到 S → 纬度错误为正
    QVERIFY2(d.latitude < 0, "内联 ASCII（count<=4）的 GPS 方向参考未被正确读取");
    QVERIFY(qAbs(d.latitude + 39.9) < 0.01);
}

void TestExifReader::pixelSizeFromHeader()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("sof14.jpg");
    // 14 位精度 JPEG：Qt 解码器不支持，但 SOF 头里的 6000×4000 是有效信息。
    // 不构造半合法 PNG（libpng 在 CI 可能 abort），只写足以解析头部的 JPEG。
    QByteArray jpeg;
    jpeg.append(char(0xFF)); jpeg.append(char(0xD8));                 // SOI
    jpeg.append(char(0xFF)); jpeg.append(char(0xC0));                 // SOF0
    jpeg.append(char(0x00)); jpeg.append(char(0x11));                 // length=17
    jpeg.append(char(0x0E));                                         // precision 14
    jpeg.append(char(0x0F)); jpeg.append(char(0xA0));                 // height 4000
    jpeg.append(char(0x17)); jpeg.append(char(0x70));                 // width 6000
    jpeg.append(char(0x03));                                         // components
    for (int i = 0; i < 9; ++i) jpeg.append(char(0x00));
    jpeg.append(char(0xFF)); jpeg.append(char(0xD9));                 // EOI

    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(jpeg), qint64(jpeg.size()));
    f.close();

    const QSize size = ExifReader::pixelSize(path);
    QVERIFY2(size == QSize(6000, 4000), "解码失败时尺寸必须从 SOF 头兜底，不能留在 0×0");
}

void TestExifReader::missingFieldsStayEmpty()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("plain.jpg");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("not an image");
    f.close();

    const ExifReader::Data d = ExifReader::read(path);
    QVERIFY(d.cameraMake.isEmpty());
    QVERIFY(d.cameraModel.isEmpty());
    QVERIFY(d.lensModel.isEmpty());
    QVERIFY(!d.hasGps);
    QVERIFY(d.toJson().isEmpty());
}
