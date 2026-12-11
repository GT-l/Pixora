#include <QTest>
#include <QGuiApplication>
#include "TestClasses.h"

// 所有测试类共享一个可执行文件；每个类独立 qExec，汇总失败数。
int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    int failures = 0;
    // 每个类强制写独立结果文件：Windows 下 QtTest 的 stdout 会进
    // OutputDebugString，CI 管道里看不到；写文件后由 CI cat 出来。
    const QString program = QCoreApplication::arguments().value(0);

    auto run = [&](QObject *testObject, const QString &tag) {
        const QStringList single{
            program,
            QStringLiteral("-o"),
            QStringLiteral("TestResults-%1.txt,txt").arg(tag),
        };
        failures += QTest::qExec(testObject, single);
    };

    auto *database = new TestDatabase();
    auto *review = new TestReviewEngine();
    auto *filesystem = new TestFileSystem();
    auto *imageCache = new TestImageCache();
    auto *photoManager = new TestPhotoManager();
    auto *organizer = new TestOrganizer();
    auto *updater = new TestUpdateChecker();
    auto *selfUpdater = new TestSelfUpdater();
    auto *pairProcessing = new TestPairProcessing();
    auto *rawMetadata = new TestRawMetadata();
    auto *exifReader = new TestExifReader();
    auto *colorProfile = new TestColorProfile();

    run(database, QStringLiteral("database"));
    run(review, QStringLiteral("review"));
    run(filesystem, QStringLiteral("filesystem"));
    run(imageCache, QStringLiteral("imagecache"));
    run(photoManager, QStringLiteral("photomanager"));
    run(organizer, QStringLiteral("organizer"));
    run(updater, QStringLiteral("updatechecker"));
    run(selfUpdater, QStringLiteral("selfupdater"));
    run(pairProcessing, QStringLiteral("pairprocessing"));
    run(rawMetadata, QStringLiteral("rawmetadata"));
    run(exifReader, QStringLiteral("exifreader"));
    run(colorProfile, QStringLiteral("colorprofile"));

    delete database;
    delete review;
    delete filesystem;
    delete imageCache;
    delete photoManager;
    delete organizer;
    delete updater;
    delete selfUpdater;
    delete pairProcessing;
    delete rawMetadata;
    delete exifReader;
    delete colorProfile;

    return failures == 0 ? 0 : 1;
}
