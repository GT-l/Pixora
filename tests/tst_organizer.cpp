#include "TestClasses.h"
#include "Database.h"
#include "Organizer.h"
#include "PhotoRepository.h"
#include "FileOperations.h"

#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QJsonArray>

void TestOrganizer::initTestCase() {}
void TestOrganizer::cleanupTestCase() {}

static QVector<pixora::PhotoRecord> seedForOrganize(const QString &dir)
{
    QVector<pixora::PhotoRecord> items;
    PhotoRepository repo;
    for (int i = 0; i < 4; ++i) {
        pixora::PhotoRecord p;
        p.id = QStringLiteral("org-%1").arg(i);
        p.path = dir + QStringLiteral("/p%1.jpg").arg(i);
        p.fileName = QStringLiteral("p%1.jpg").arg(i);
        p.format = QStringLiteral("JPEG");
        p.rating = (i == 0) ? 5 : 3;
        p.colorLabel = (i == 0) ? pixora::ColorLabel::Red : pixora::ColorLabel::Green;
        QFile f(p.path);
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral("data%1").arg(i).toUtf8());
        f.close();
        repo.upsert(p);
        items.push_back(p);
    }
    return items;
}

void TestOrganizer::previewCounts()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/o.sqlite3"));
    const auto items = seedForOrganize(dir.path());
    pixora::Organizer organizer;
    const QJsonArray preview = organizer.preview(pixora::OrganizeRule::ByRating, items,
                                                  dir.path() + QStringLiteral("/out"));
    QVERIFY(preview.size() == 6);
    int total = 0;
    for (const QJsonValue &v : preview) total += v.toObject().value(QStringLiteral("count")).toInt();
    QCOMPARE(total, 4);
}

void TestOrganizer::copyByRating()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/o.sqlite3"));
    const auto items = seedForOrganize(dir.path());
    pixora::Organizer organizer;
    const auto report = organizer.execute(pixora::OrganizeRule::ByRating, items,
                                          dir.path() + QStringLiteral("/out"), false);
    QCOMPARE(report.succeeded, 4);
    QCOMPARE(report.failed, 0);
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/out/5星照片/p0.jpg")));
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/out/3星照片/p1.jpg")));
    // 复制后原始文件必须仍在
    for (const pixora::PhotoRecord &p : items) QVERIFY(QFile::exists(p.path));
}

void TestOrganizer::conflictRename()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/o.sqlite3"));
    const auto items = seedForOrganize(dir.path());
    pixora::Organizer organizer;
    organizer.execute(pixora::OrganizeRule::ByRating, items, dir.path() + QStringLiteral("/out"), false);
    const auto report = organizer.execute(pixora::OrganizeRule::ByRating, items,
                                          dir.path() + QStringLiteral("/out"), false,
                                          pixora::ConflictPolicy::AutoRename);
    QCOMPARE(report.succeeded, 4);
    QVERIFY(report.renamed >= 4);
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/out/5星照片/p0 (1).jpg")));
}

void TestOrganizer::noSilentOverwrite()
{
    const QString target = QDir::temp().filePath(QStringLiteral("pixora-conflict-test.txt"));
    QFile::remove(target);
    QFile f1(target);
    f1.open(QIODevice::WriteOnly);
    f1.write("original");
    f1.close();

    const QString source = QDir::temp().filePath(QStringLiteral("pixora-conflict-source.txt"));
    QFile f2(source);
    f2.open(QIODevice::WriteOnly);
    f2.write("new");
    f2.close();

    pixora::FileOperations ops;
    // 未显式指定 Overwrite 时不得静默覆盖（AutoRename 是默认）
    const auto result = ops.copy(source, target, pixora::ConflictPolicy::AutoRename);
    QVERIFY(result.ok);
    QVERIFY(result.target != target);

    QFile check(target);
    check.open(QIODevice::ReadOnly);
    QCOMPARE(check.readAll(), QByteArray("original"));
    QFile::remove(target);
    QFile::remove(result.target);
    QFile::remove(source);
}


void TestOrganizer::exportFlattened()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/o.sqlite3"));
    const auto items = seedForOrganize(dir.path());
    pixora::Organizer organizer;
    const QString target = dir.path() + QStringLiteral("/exported");

    // 导出：直接落到目标目录本身，不建任何分类子目录（与分类整理的区别）
    const auto report = organizer.exportTo(target, items, false);
    QCOMPARE(report.succeeded, 4);
    QVERIFY(QFile::exists(target + QStringLiteral("/p0.jpg")));
    QVERIFY(QFile::exists(target + QStringLiteral("/p3.jpg")));
    // 不应出现「3星照片」这类分类子目录
    QVERIFY(!QDir(target).exists(QStringLiteral("3星照片")));
    // 导出是复制：原文件仍在
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/p0.jpg")));
}

void TestOrganizer::exportPairFileTarget()
{
    QTemporaryDir dir;
    Database::instance().open(dir.path() + QStringLiteral("/o.sqlite3"));
    auto items = seedForOrganize(dir.path());
    const QString raw = dir.path() + QStringLiteral("/p0.ARW");
    QFile rf(raw);
    rf.open(QIODevice::WriteOnly);
    rf.write("raw");
    rf.close();
    items[0].companionPath = raw;
    items[0].companionFormat = QStringLiteral("ARW");

    Organizer organizer;

    // 仅 JPG：主文件 4 张全部导出，伴生 RAW 不跟出去
    const QString jpgOnly = dir.path() + QStringLiteral("/jpg_only");
    const auto jpgReport = organizer.exportTo(jpgOnly, items, false,
                                              ConflictPolicy::AutoRename,
                                              PairFileTarget::MainOnly);
    QCOMPARE(jpgReport.succeeded, 4);
    QVERIFY(QFile::exists(jpgOnly + QStringLiteral("/p0.jpg")));
    QVERIFY(!QFile::exists(jpgOnly + QStringLiteral("/p0.ARW")));

    // 仅 RAW：只导出有伴生的那一份，主 JPG 不跟出去
    const QString rawOnly = dir.path() + QStringLiteral("/raw_only");
    const auto rawReport = organizer.exportTo(rawOnly, items, false,
                                              ConflictPolicy::AutoRename,
                                              PairFileTarget::CompanionOnly);
    QCOMPARE(rawReport.succeeded, 1);
    QVERIFY(!QFile::exists(rawOnly + QStringLiteral("/p0.jpg")));
    QVERIFY(QFile::exists(rawOnly + QStringLiteral("/p0.ARW")));

    // 一起：4 张 JPG + 1 份 ARW
    const QString both = dir.path() + QStringLiteral("/both");
    const auto bothReport = organizer.exportTo(both, items, false,
                                               ConflictPolicy::AutoRename,
                                               PairFileTarget::Both);
    QCOMPARE(bothReport.succeeded, 5);
    QVERIFY(QFile::exists(both + QStringLiteral("/p0.jpg")));
    QVERIFY(QFile::exists(both + QStringLiteral("/p0.ARW")));
}

#include "tst_organizer.moc"
using namespace pixora;
