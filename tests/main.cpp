#include <QTest>
#include <QGuiApplication>
#include "TestClasses.h"

// 所有测试类共享一个可执行文件；每个类独立 qExec，汇总失败数。
int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    int failures = 0;
    const QStringList args = QCoreApplication::arguments();

    auto run = [&](QObject *testObject) {
        // 只传程序名，避免 -o 等参数被多个测试类重复处理
        QStringList single;
        if (!args.isEmpty()) single << args.first();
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

    run(database);
    run(review);
    run(filesystem);
    run(imageCache);
    run(photoManager);
    run(organizer);
    run(updater);
    run(selfUpdater);

    delete database;
    delete review;
    delete filesystem;
    delete imageCache;
    delete photoManager;
    delete organizer;
    delete updater;
    delete selfUpdater;

    return failures == 0 ? 0 : 1;
}
