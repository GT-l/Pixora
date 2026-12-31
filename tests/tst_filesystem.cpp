#include "TestClasses.h"
#include "FileOperations.h"
#include "XmpMetadata.h"
#include "FileScanner.h"
#include "FolderTreeModel.h"
#include "RawMetadata.h"

#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include <QTextStream>

void TestFileSystem::supportedFormats()
{
    const auto exts = pixora::FileScanner::supportedExtensions();
    QVERIFY(exts.contains(QStringLiteral("jpg")));
    QVERIFY(exts.contains(QStringLiteral("heic")));
    QVERIFY(exts.contains(QStringLiteral("cr3")));
    QCOMPARE(pixora::FileScanner::extensionFormat(QStringLiteral("JPG")), QStringLiteral("JPEG"));
}

void TestFileSystem::fileIdentityStable()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/a.jpg");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("test");
    f.close();

    const QString id1 = pixora::FileScanner::fileIdentity(path);
    const QString id2 = pixora::FileScanner::fileIdentity(path);
    QCOMPARE(id1, id2);
    QVERIFY(!id1.isEmpty());
}

void TestFileSystem::scanFolder()
{
    QTemporaryDir dir;
    for (int i = 0; i < 5; ++i) {
        QFile f(dir.path() + QStringLiteral("/p%1.jpg").arg(i));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
    }
    QFile notImage(dir.path() + QStringLiteral("/notes.txt"));
    QVERIFY(notImage.open(QIODevice::WriteOnly));
    notImage.write("n");
    notImage.close();

    pixora::FileScanner scanner;
    QSignalSpy spy(&scanner, &pixora::FileScanner::finished);
    scanner.scan(dir.path(), false);
    QTRY_VERIFY(!spy.isEmpty());

    const auto photos = qvariant_cast<QVector<pixora::PhotoRecord>>(spy.first().at(0));
    QCOMPARE(photos.size(), 5);
    QCOMPARE(photos[0].format, QStringLiteral("JPEG"));
}

void TestFileSystem::scanRecoversSizeForUnsupportedJpeg()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // 14 位精度 JPEG：Qt 的 size()/read() 都可能失败，但 SOF 头仍有 6000×4000。
    // 这是「EXIF 有、文件信息没有」的真实样本形态（v1.5.3 回归）。
    QByteArray jpeg;
    jpeg.append(char(0xFF)); jpeg.append(char(0xD8));
    jpeg.append(char(0xFF)); jpeg.append(char(0xC0));
    jpeg.append(char(0x00)); jpeg.append(char(0x11));
    jpeg.append(char(0x0E));
    jpeg.append(char(0x0F)); jpeg.append(char(0xA0));   // height 4000
    jpeg.append(char(0x17)); jpeg.append(char(0x70));   // width 6000
    jpeg.append(char(0x03));
    for (int i = 0; i < 9; ++i) jpeg.append(char(0x00));
    jpeg.append(char(0xFF)); jpeg.append(char(0xD9));

    QFile f(dir.path() + QStringLiteral("/precision14.jpg"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(jpeg);
    f.close();

    pixora::FileScanner scanner;
    QSignalSpy spy(&scanner, &pixora::FileScanner::finished);
    scanner.scan(dir.path(), false);
    QVERIFY(spy.wait(5000));
    const auto photos = spy.at(0).at(0).value<QVector<pixora::PhotoRecord>>();
    QCOMPARE(photos.size(), 1);
    QVERIFY2(photos.at(0).width == 6000, "扫描阶段必须保留 SOF 头尺寸，不能留 0");
    QVERIFY2(photos.at(0).height == 4000, "扫描阶段必须保留 SOF 头尺寸，不能留 0");
}

void TestFileSystem::copyAndConflict()
{
    QTemporaryDir dir;
    const QString src = dir.path() + QStringLiteral("/a.jpg");
    QFile f(src);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("abc");
    f.close();

    pixora::FileOperations ops;
    const QString dst = dir.path() + QStringLiteral("/out/a.jpg");
    const auto r1 = ops.copy(src, dst);
    QVERIFY(r1.ok);
    QVERIFY(QFile::exists(dst));

    const auto r2 = ops.copy(src, dst, pixora::ConflictPolicy::AutoRename);
    QVERIFY(r2.ok);
    QVERIFY(r2.target != dst);          // 自动重命名
    QVERIFY(QFile::exists(r2.target));

    const auto r3 = ops.copy(src, dst, pixora::ConflictPolicy::Skip);
    QVERIFY(r3.ok);
    QCOMPARE(r3.error, QStringLiteral("skipped:exists"));
}

void TestFileSystem::trashKeepsOriginal()
{
    QTemporaryDir dir;
    const QString p = dir.path() + QStringLiteral("/t.jpg");
    QFile f(p);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
    f.close();

    // 在 CI 环境中 osascript / SHFileOperation 可能不可用；
    // 这里只验证 FileOperations 不静默永久删除原始文件（失败时文件仍在）。
    pixora::FileOperations ops;
    const auto result = ops.trash(p);
    if (!result.ok)
        QVERIFY(QFile::exists(p));
}

void TestFileSystem::cleanupTestCase() {}


void TestFileSystem::rawExtensionsCoverAllVendors()
{
    // 扫描白名单必须与 RawMetadata::isRawSuffix / PixoraTypes::isRawFormat 一致：
    // 缺一个后缀 = 该厂商的 RAW 根本不出现在列表里（奥林巴斯 ORF 就是这样漏掉的）。
    const auto exts = pixora::FileScanner::supportedExtensions();
    for (const QString &raw : { QStringLiteral("orf"), QStringLiteral("rw2"),
                                QStringLiteral("pef"), QStringLiteral("srw"),
                                QStringLiteral("crw"), QStringLiteral("nrw"),
                                QStringLiteral("dng"), QStringLiteral("cr2"),
                                QStringLiteral("cr3"), QStringLiteral("nef"),
                                QStringLiteral("arw"), QStringLiteral("raf") }) {
        QVERIFY2(exts.contains(raw), qPrintable(QStringLiteral("缺少 RAW 后缀：%1").arg(raw)));
        QVERIFY2(pixora::RawMetadata::isRawSuffix(raw), qPrintable(raw));
        QVERIFY2(pixora::isRawFormat(raw.toUpper()), qPrintable(raw));
    }
}

void TestFileSystem::scanIncludesOlympusOrf()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // 最小 ORF：IIRO 私有 magic + IFD0（方向 6，5184×3888）
    QByteArray orf;
    orf += QByteArray("IIRO", 4);
    orf += char(0x08); orf += char(0x00); orf += char(0x00); orf += char(0x00);
    orf += char(0x03); orf += char(0x00);
    const auto entryShort = [](quint16 tag, quint16 value) {
        QByteArray e;
        e += char(tag & 0xFF); e += char((tag >> 8) & 0xFF);
        e += char(0x03); e += char(0x00);
        e += char(0x01); e += char(0x00); e += char(0x00); e += char(0x00);
        e += char(value & 0xFF); e += char((value >> 8) & 0xFF);
        e += char(0x00); e += char(0x00);
        return e;
    };
    const auto entryLong = [](quint16 tag, quint32 value) {
        QByteArray e;
        e += char(tag & 0xFF); e += char((tag >> 8) & 0xFF);
        e += char(0x04); e += char(0x00);
        e += char(0x01); e += char(0x00); e += char(0x00); e += char(0x00);
        e += char(value & 0xFF); e += char((value >> 8) & 0xFF);
        e += char((value >> 16) & 0xFF); e += char((value >> 24) & 0xFF);
        return e;
    };
    orf += entryShort(0x0112, 6);
    orf += entryLong(0x0100, 5184);
    orf += entryLong(0x0101, 3888);
    orf += char(0x00); orf += char(0x00); orf += char(0x00); orf += char(0x00);

    QFile f(dir.path() + QStringLiteral("/PA123456.ORF"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(orf);
    f.close();

    pixora::FileScanner scanner;
    QSignalSpy spy(&scanner, &pixora::FileScanner::finished);
    scanner.scan(dir.path(), false);
    QVERIFY(spy.wait(5000));
    const auto photos = spy.at(0).at(0).value<QVector<pixora::PhotoRecord>>();
    QCOMPARE(photos.size(), 1);
    QCOMPARE(photos.at(0).format, QStringLiteral("ORF"));
    // 方向 6 → 显示宽高交换
    QCOMPARE(photos.at(0).width, 3888);
    QCOMPARE(photos.at(0).height, 5184);
}

void TestFileSystem::sidecarExport()
{
    QTemporaryDir dir;
    QFile raw(dir.filePath(QStringLiteral("pair.dng")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    raw.write("raw");
    raw.close();
    QVERIFY(!XmpMetadata::write(raw.fileName(), 4, ColorLabel::Blue, ReviewState::Kept));
    const QString out = dir.filePath(QStringLiteral("out/pair.dng"));
    QVERIFY(QDir().mkpath(QFileInfo(out).absolutePath()));
    QVERIFY(!XmpMetadata::write(out, 1, ColorLabel::None, ReviewState::Pending));
    FileOperations ops;
    QCOMPARE(ops.copy(raw.fileName(), out, ConflictPolicy::Skip).error, QStringLiteral("skipped:exists"));
    QVERIFY(!QFile::exists(out));
    const auto moved = ops.move(raw.fileName(), out);
    QVERIFY(moved.ok);
    QVERIFY(!raw.exists());
    QVERIFY(moved.target != out);
    QCOMPARE(XmpMetadata::read(moved.target).rating, 4);
    QCOMPARE(XmpMetadata::read(out).rating, 1);
    QVERIFY(QFile::exists(XmpMetadata::sidecarPath(raw.fileName())));
#ifdef Q_OS_UNIX
    const auto other = dir.filePath("other.dng");
    QVERIFY(QFile::copy(moved.target, other));
    QVERIFY(QFile::link(other, XmpMetadata::sidecarPath(other)));
    QVERIFY(XmpMetadata::write(other, 5, ColorLabel::Red, ReviewState::Kept));
    QFile untouched(other);
    QVERIFY(untouched.open(QIODevice::ReadOnly));
    QCOMPARE(untouched.readAll(), QByteArray("raw"));
#endif
}

void TestFileSystem::safeOverwrite()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("原片 1.jpg"));
    QFile source(path);
    QVERIFY(source.open(QIODevice::WriteOnly));
    QCOMPARE(source.write("original"), 8);
    source.close();
    FileOperations ops;
    QVERIFY(!ops.copy(path, path, ConflictPolicy::Overwrite).ok);
    QVERIFY(!ops.move(path, dir.filePath(QStringLiteral("./原片 1.jpg")), ConflictPolicy::Overwrite).ok);
    QVERIFY(source.open(QIODevice::ReadOnly));
    QCOMPARE(source.readAll(), QByteArray("original"));
    source.close();

    QFile dest(dir.filePath(QStringLiteral("other.jpg")));
    QVERIFY(dest.open(QIODevice::WriteOnly));
    QCOMPARE(dest.write("old"), 3);
    dest.close();
    QVERIFY(ops.move(path, dest.fileName(), ConflictPolicy::Skip).ok);
    QVERIFY(source.exists());
    QCOMPARE(dest.size(), 3);
    QVERIFY(ops.move(path, dest.fileName(), ConflictPolicy::Overwrite).ok);
    QVERIFY(!source.exists());
    QVERIFY(dest.open(QIODevice::ReadOnly));
    QCOMPARE(dest.readAll(), QByteArray("original"));
}

using namespace pixora;

void TestFileSystem::latestScanWins()
{
    QTemporaryDir first, second;
    QImage source(48, 32, QImage::Format_RGB32);
    source.fill(Qt::blue);
    QVERIFY(source.save(first.filePath("a.jpg")));
    const auto path = second.filePath("b.jpg");
    QVERIFY(source.save(path));
    QVERIFY(!XmpMetadata::write(path, 4, ColorLabel::Red, ReviewState::Kept));
    FileScanner scanner;
    QSignalSpy cancelled(&scanner, &FileScanner::cancelled);
    QVector<PhotoRecord> photos;
    int completed = 0;
    connect(&scanner, &FileScanner::finished, this, [&](const QVector<PhotoRecord> &result) {
        ++completed;
        photos = result;
    });
    scanner.scan(first.path());
    scanner.scan(second.path());
    QTRY_COMPARE(completed, 1);
    QCOMPARE(photos.size(), 1);
    QCOMPARE(photos.first().path, path);
    QCOMPARE(photos.first().rating, 4);
    QCOMPARE(photos.first().colorLabel, ColorLabel::Red);
    QCOMPARE(photos.first().reviewState, ReviewState::Kept);
    QCOMPARE(cancelled.size(), 0);
    scanner.scan(first.path());
    scanner.cancel();
    QTRY_COMPARE(cancelled.size(), 1);
    QCOMPARE(completed, 1);
}

void TestFileSystem::folderCounts()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    QFile photo(dir.filePath("sub/photo.JPG"));
    QVERIFY(photo.open(QIODevice::WriteOnly));
    photo.write("data");
    photo.close();
    FolderTreeModel model;
    QSignalSpy changes(&model, &FolderTreeModel::dataChanged);
    model.setRoot(dir.filePath("sub"));
    model.refreshCounts();
    model.setRoot(dir.path());
    model.refreshCounts();
    QTRY_COMPARE(changes.size(), 1);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(0), FolderTreeModel::PhotoCountRole).toInt(), 0);
    QCOMPARE(model.data(model.index(1), FolderTreeModel::PhotoCountRole).toInt(), 1);
}
