#include "TestClasses.h"
#include "FileOperations.h"
#include "FileScanner.h"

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

#include "tst_filesystem.moc"
using namespace pixora;
