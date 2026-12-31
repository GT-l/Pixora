#include <QTest>

#include "TestClasses.h"
#include "ColorProfile.h"
#include "FileScanner.h"
#include "PhotoFormats.h"
#include "RawMetadata.h"
#include "XmpMetadata.h"

#include <QColorSpace>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>

using namespace pixora;

namespace {

void put32In(QByteArray &b, int off, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b[off + i] = static_cast<char>((v >> (24 - i * 8)) & 0xFF);
}

// 构造最小 ICC：128 字节头 + 1 个 desc 标签，文本为 "Hasselblad RGB"
QByteArray makeHasselbladIcc(const QByteArray &name)
{
    // 128 字节头 + 4 字节 tag count + 1 条 12 字节 tag 记录 = 144 字节，
    // 少 resize 会写到 QByteArray 边界外，tag 记录根本不存在。
    QByteArray icc(144, char(0));
    auto put32 = [&icc](int off, quint32 v) {
        for (int i = 0; i < 4; ++i)
            icc[off + i] = static_cast<char>((v >> (24 - i * 8)) & 0xFF);
    };
    put32(0, static_cast<quint32>(144 + 12 + name.size() + 1));
    icc[36] = 'a'; icc[37] = 'c'; icc[38] = 's'; icc[39] = 'p';
    put32(128, 1);
    icc[132] = 'd'; icc[133] = 'e'; icc[134] = 's'; icc[135] = 'c';
    put32(136, 144);
    put32(140, static_cast<quint32>(12 + name.size() + 1));

    QByteArray desc(12, char(0));
    desc[0] = 'd'; desc[1] = 'e'; desc[2] = 's'; desc[3] = 'c';
    put32In(desc, 8, static_cast<quint32>(name.size() + 1));
    desc += name;
    desc += char(0);
    return icc + desc;
}

} // namespace

void TestColorProfile::hasselbladFormatsCovered()
{
    // 三处清单必须一致：扫描白名单 / RAW 后缀 / RAW 角标
    for (const QString &raw : { QStringLiteral("3fr"), QStringLiteral("fff"),
                                QStringLiteral("iiq"), QStringLiteral("mos"),
                                QStringLiteral("x3f"), QStringLiteral("erf"),
                                QStringLiteral("mef"), QStringLiteral("rwl") }) {
        QVERIFY2(FileScanner::supportedExtensions().contains(raw), qPrintable(raw));
        QVERIFY2(RawMetadata::isRawSuffix(raw), qPrintable(raw));
        QVERIFY2(isRawFormat(raw.toUpper()), qPrintable(raw));
        QVERIFY2(formats::isRawSuffix(raw), qPrintable(raw));
    }
}

void TestColorProfile::detectHasselbladBySuffixAndHeader()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString raw = dir.filePath(QStringLiteral("A.3FR"));
    QFile f(raw);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("II*\0placeholder", 14);
    f.close();
    QVERIFY(ColorProfile::isHasselblad(raw));

    const QString tiff = dir.filePath(QStringLiteral("B.tif"));
    QFile t(tiff);
    QVERIFY(t.open(QIODevice::WriteOnly));
    QByteArray head(2048, char(0));
    head.replace(0, 2, "II");
    head.replace(256, 11, "Hasselblad");
    t.write(head);
    t.close();
    QVERIFY(ColorProfile::isHasselblad(tiff));

    const QString other = dir.filePath(QStringLiteral("C.jpg"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::white);
    QVERIFY(image.save(other, "JPEG"));
    QVERIFY(!ColorProfile::isHasselblad(other));
}

void TestColorProfile::iccDescriptionParsed()
{
    const QByteArray icc = makeHasselbladIcc(QByteArray("Hasselblad RGB"));
    QCOMPARE(ColorProfile::iccDescription(icc), QStringLiteral("Hasselblad RGB"));
    QVERIFY(ColorProfile::iccDescription(QByteArray()).isEmpty());
}

void TestColorProfile::displayConversion()
{
    // 非 sRGB 的内嵌色彩空间必须转成 sRGB 再显示，否则颜色发灰。
    QImage wide(8, 8, QImage::Format_ARGB32);
    // 用线性 sRGB 做稳定断言：Adobe RGB 与 sRGB 原色高度重合，
    // 8bit 量化后差异只有 1–2 级，跨平台 CI 不可靠；线性→伽马曲线的
    // 中间调 128→188 差异足够大，验证的是同一条 convertToColorSpace 链路。
    wide.fill(QColor(128, 128, 128));
    wide.setColorSpace(QColorSpace(QColorSpace::SRgbLinear));
    QVERIFY(wide.colorSpace().isValid());

    const QImage srgb = ColorProfile::toDisplayColorSpace(wide);
    QVERIFY(!srgb.isNull());
    QCOMPARE(srgb.format(), QImage::Format_ARGB32);
    QCOMPARE(srgb.colorSpace(), QColorSpace(QColorSpace::SRgb));
    QVERIFY(srgb.pixel(0, 0) != wide.pixel(0, 0));   // 像素值确实被转换

    // 已为 sRGB 的图片不应被改动颜色
    QImage normal(4, 4, QImage::Format_ARGB32);
    normal.fill(QColor(10, 20, 30));
    const QImage same = ColorProfile::toDisplayColorSpace(normal);
    QCOMPARE(same.pixel(0, 0), normal.pixel(0, 0));
}

void TestColorProfile::jpegExportEmbedsIcc()
{
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("C.tif"));

    QImage image(32, 32, QImage::Format_RGB32);
    image.fill(QColor(30, 80, 160));
    QVERIFY(image.save(source, "TIFF"));

    QByteArray jpeg;
    QString error;
    QVERIFY2(ColorProfile::encodeJpeg(source, jpeg, 95, &error), qPrintable(error));
    const QString target = dir.filePath(QStringLiteral("C.jpg"));
    QFile f(target);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(jpeg), jpeg.size());
    f.close();

    QCOMPARE(jpeg.left(2), QByteArray("\xFF\xD8"));
    // 直接验证 ICC 注入：不依赖 Qt 写 TIFF 时是否顺便写了 ICC tag，测试才可重复。
    const QByteArray icc = makeHasselbladIcc(QByteArray("Hasselblad RGB"));
    QVERIFY(ColorProfile::injectIccIntoJpeg(jpeg, icc));
    QVERIFY(jpeg.contains(QByteArray("ICC_PROFILE")));
    QVERIFY(ColorProfile::injectIccIntoJpeg(jpeg, icc));   // 重复注入不应叠加多份
    QCOMPARE(jpeg.count(QByteArray("ICC_PROFILE")), 1);
    QImage decoded(target);
    QVERIFY(!decoded.isNull());
}

void TestColorProfile::tiffXmpUsesSidecar()
{
    QTemporaryDir dir;
    const QString tiff = dir.filePath(QStringLiteral("H.tif"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(tiff, "TIFF"));
    QFile before(tiff);
    QVERIFY(before.open(QIODevice::ReadOnly));
    const QByteArray original = before.readAll();
    before.close();

    QVERIFY(!XmpMetadata::write(tiff, 4, ColorLabel::Green, ReviewState::Kept));
    const QFileInfo fi(tiff);
    QCOMPARE(QFileInfo(tiff).size(), original.size());
    QVERIFY(QFile::exists(XmpMetadata::sidecarPath(tiff)));
    QCOMPARE(XmpMetadata::read(tiff).rating, 4);
    QCOMPARE(XmpMetadata::read(tiff).color, ColorLabel::Green);

    QFile after(tiff);
    QVERIFY(after.open(QIODevice::ReadOnly));
    QCOMPARE(after.readAll(), original);   // 原文件字节完全不变
}

void TestColorProfile::jpegXmpStillEmbedded()
{
    QTemporaryDir dir;
    const QString jpeg = dir.filePath(QStringLiteral("J.jpg"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(jpeg, "JPEG"));
    QVERIFY(!XmpMetadata::write(jpeg, 5, ColorLabel::Red, ReviewState::Rejected));
    QVERIFY(XmpMetadata::writesEmbedded(jpeg));
    QVERIFY(!QFile::exists(XmpMetadata::sidecarPath(jpeg)));
    QCOMPARE(XmpMetadata::read(jpeg).rating, 5);
}

void TestColorProfile::profileRoundTrip()
{
    QTemporaryDir dir;
    const auto icc = QColorSpace(QColorSpace::DisplayP3).iccProfile();
    QVERIFY(icc.size() > 128);
    // BigTIFF 两种字节序，目录超出头部预读范围。
    for (bool little : {true, false}) {
        const int offset = 600 * 1024;
        QByteArray data(offset + 36, '\0');
        auto put = [&](int at, quint64 value, int size) {
            for (int i = 0; i < size; ++i)
                data[at + (little ? i : size - i - 1)] = char(value >> (8 * i));
        };
        data[0] = data[1] = little ? 'I' : 'M';
        put(2, 43, 2);
        put(4, 8, 2);
        put(8, offset, 8);
        put(offset, 1, 8);
        put(offset + 8, 0x8773, 2);
        put(offset + 10, 7, 2);
        put(offset + 12, icc.size(), 8);
        put(offset + 20, data.size(), 8);
        QFile f(dir.filePath("sample.tif"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data + icc);
        f.close();
        QCOMPARE(ColorProfile::embeddedIcc(f.fileName()), icc);
        QVERIFY(f.resize(data.size() + 1));
        QVERIFY(ColorProfile::embeddedIcc(f.fileName()).isEmpty());
    }

    QImage image(32, 48, QImage::Format_RGBA64);
    image.fill(QColor(128, 64, 32));
    image.setColorSpace(QColorSpace::DisplayP3);
    const auto source = dir.filePath("p3.tif");
    QVERIFY(image.save(source));
    QCOMPARE(QImage(source).depth(), 64);
    QByteArray jpeg;
    QVERIFY(ColorProfile::encodeJpeg(source, jpeg, 97, nullptr));
    QVERIFY(!QImage::fromData(jpeg).isNull());
    QFile out(dir.filePath("p3.jpg"));
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(jpeg);
    out.close();
    QCOMPARE(ColorProfile::embeddedIcc(out.fileName()), icc);
    const auto multi = icc + QByteArray(130000, 'm');
    QVERIFY(ColorProfile::injectIccIntoJpeg(jpeg, multi));
    const auto length = jpeg.size();
    QVERIFY(ColorProfile::injectIccIntoJpeg(jpeg, multi));
    QCOMPARE(jpeg.size(), length);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(jpeg);
    out.close();
    QCOMPARE(ColorProfile::embeddedIcc(out.fileName()), multi);
    QVERIFY(out.resize(65540));
    QVERIFY(ColorProfile::embeddedIcc(out.fileName()).isEmpty());
}
