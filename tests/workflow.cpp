#include <QScopeGuard>
#include "AppController.h"
#include "PhotoLibrary.h"
#include "FilterModel.h"
#include "Database.h"
#include "ImageCache.h"
#include "PhotoRepository.h"
#include "PreviewImageProvider.h"
#include <atomic>
#include "ReviewEngine.h"
#include "SystemIconProvider.h"
#include "XmpMetadata.h"
#include <QGuiApplication>
#include <QProcess>
#include <QProcessEnvironment>
#include <cstdlib>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QTemporaryDir>
#include <QTest>
#include <QColorSpace>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

// 只统计交给 QML 的逻辑流量，不保留 QImage 引用，不把共享像素重复计入 RSS。
class MeteredProvider final : public pixora::PreviewImageProvider
{
public:
    using PreviewImageProvider::PreviewImageProvider;
    std::atomic<qint64> returned{0}, shared{0}, misses{0};
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        auto image = PreviewImageProvider::requestImage(id, size, requested);
        if (image.isNull()) ++misses;
        else {
            returned += image.sizeInBytes();
            if (!image.isDetached()) shared += image.sizeInBytes();
        }
        return image;
    }
};

static bool until(const std::function<bool()> &condition)
{
    return QTest::qWaitFor(condition, 90000);
}

#define REQUIRE(x) do { if (!(x)) { qCritical() << #x << __LINE__; return 1; } } while (false)

int main(int argc, char **argv)
{
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto original = QDir::currentPath();
    const auto restore = qScopeGuard([&] { QDir::setCurrent(original); });
    REQUIRE(QDir::setCurrent(root.path()));
    for (auto key : {"XDG_CONFIG_HOME","XDG_CACHE_HOME","XDG_DATA_HOME"})
        qputenv(key, root.path().toUtf8());
    QGuiApplication gui(argc, argv);
#ifndef Q_OS_LINUX
    QStandardPaths::setTestModeEnabled(true);
#endif
    QCoreApplication::setApplicationName("PixoraWorkflow-" + QFileInfo(root.path()).fileName());
    QCoreApplication::setOrganizationName("PixoraWorkflow");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
    // 子进程只能在父进程给出的空临时工作目录中生成样本。
    const bool child = gui.arguments().contains("--seed-restart");
    if (child || gui.arguments().contains("--restart")) {
        const auto path = child ? original : root.filePath("restart");
        if (child) {
            REQUIRE(QFileInfo(path).fileName() == "restart");
            REQUIRE(QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
        } else {
            REQUIRE(QDir().mkdir(path));
            QProcess writer;
            // _Exit 跳过子进程析构，所有临时目录由父进程回收。
            auto env = QProcessEnvironment::systemEnvironment();
            for (const auto &key : {"TMPDIR", "TEMP", "TMP"}) env.insert(key, root.path());
            writer.setProcessEnvironment(env);
            writer.setWorkingDirectory(path);
            writer.setProcessChannelMode(QProcess::ForwardedChannels);
            writer.start(gui.applicationFilePath(), {"--seed-restart"});
            REQUIRE(writer.waitForFinished(30000) && writer.exitCode() == 0);
        }
        pixora::AppController controller;
        REQUIRE(!pixora::Database::instance().open(path + "/database.sqlite3"));
        auto *model = qobject_cast<pixora::PhotoLibrary *>(controller.photos());
        auto *queue = qobject_cast<pixora::ReviewEngine *>(controller.review());
        if (child) {
            QImage sample(64, 128, QImage::Format_RGB32);
            sample.fill(Qt::blue);
            for (int i = 0; i < 3; ++i)
                REQUIRE(sample.save(path + QString("/photo%1.jpg").arg(i)));
            REQUIRE(controller.openFolder(path));
            REQUIRE(until([&] { return !controller.scanning(); }));
            REQUIRE(controller.enterReviewAll());
            controller.reviewKeep();
            queue->reject();
            controller.reviewSetRating(2);
            REQUIRE(model->finishWrites());
            std::_Exit(0); // 不调用 exit() 或析构函数，模拟持久化完成后突然结束。
        }
        if (gui.arguments().contains("--open-first")) {
            REQUIRE(controller.openFolder(path));
            REQUIRE(until([&] { return !controller.scanning(); }));
        }
        REQUIRE(controller.resumeReview());
        REQUIRE(until([&] { return !controller.scanning(); }));
        REQUIRE(queue->currentIndex() == 1 && queue->total() == 2);
        for (const auto &photo : queue->queue()) REQUIRE(model->rowForId(photo.id) >= 0);
        for (const auto &photo : queue->rejectedPhotos()) REQUIRE(model->rowForId(photo.id) >= 0);
        REQUIRE(queue->keptCount() == 1 && queue->rejectedCount() == 1);
        const auto current = queue->queue().at(1).path;
        REQUIRE(pixora::XmpMetadata::read(current).rating == 2);
        controller.reviewSetRating(5);
        controller.reviewSetColor(int(pixora::ColorLabel::Blue));
        REQUIRE(model->finishWrites());
        REQUIRE(pixora::XmpMetadata::read(current).rating == 5);
        REQUIRE(pixora::XmpMetadata::read(current).color == pixora::ColorLabel::Blue);
        REQUIRE(controller.confirmReview());
        REQUIRE(!queue->canResume());
        REQUIRE(QDir(path).entryList({"*.jpg"}, QDir::Files).size() == 3);
        qInfo() << "restart_regrade_ok";
        return 0;
    }
    const QString folder = root.filePath("photos");
    REQUIRE(QDir().mkpath(folder));
    QImage image(1200, 1800, QImage::Format_RGB32);
    image.fill(Qt::cyan);
    const QString seed = root.filePath("seed.jpg");
    REQUIRE(image.save(seed));
    QFile input(seed);
    REQUIRE(input.open(QIODevice::ReadOnly));
    const auto bytes = input.readAll();
    for (int i = 0; i < 20001; ++i) {
        QFile file(folder + QString("/p%1.jpg").arg(i, 5, 10, QChar('0')));
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write(bytes) == bytes.size());
    }
    const auto tiff = folder + "/tiff.tif";
    auto deep = image.convertToFormat(QImage::Format_RGBA64);
    deep.setColorSpace(QColorSpace::DisplayP3);
    REQUIRE(deep.save(tiff));
    REQUIRE(QImage(tiff).depth() == 64);
    REQUIRE(QFile::copy(seed, folder + "/p00000.ARW")); // 只模拟同名配对
    QFile broken(folder + "/broken.jpg");
    REQUIRE(broken.open(QIODevice::WriteOnly));
    broken.write("corrupt");
    broken.close();

    pixora::AppController app;
    app.setPairProcessing(true);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("App", &app);
    engine.rootContext()->setContextProperty("AppVersion", "benchmark");
    const bool profile = gui.arguments().contains("--profile");
    auto *cache = app.findChild<pixora::ImageCache *>();
    REQUIRE(cache);
    auto *provider = new MeteredProvider(cache);
    engine.addImageProvider("pixora", provider);
    engine.addImageProvider("sysicons", new pixora::SystemIconProvider());
    engine.load(QUrl("qrc:/qml/main.qml"));
    REQUIRE(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto *library = qobject_cast<pixora::PhotoLibrary *>(app.photos());
    auto *review = qobject_cast<pixora::ReviewEngine *>(app.review());
    REQUIRE(window && library && review);
    auto sample = [&](const char *stage) {
        if (!profile) return;
        qint64 rss = -1, peak = -1;
        QFile proc("/proc/self/status");
        if (proc.open(QIODevice::ReadOnly)) {
            for (const auto &line : proc.readAll().split('\n')) {
                if (line.startsWith("VmRSS:")) rss = line.simplified().split(' ').at(1).toLongLong();
                if (line.startsWith("VmHWM:")) peak = line.simplified().split(' ').at(1).toLongLong();
            }
        }
        qInfo() << "MEM" << stage << rss << peak << cache->memoryBytes()/1024
                << app.pendingImageTasks() << library->rowCount() << pixora::PhotoRepository().count()
                << review->rowCount() << provider->returned.load()/1024
                << provider->shared.load()/1024 << provider->misses.load();
    };
    sample("window");
    QElapsedTimer timer;
    timer.start();
    REQUIRE(app.openFolder(folder));
    REQUIRE(app.openFolder(root.path()));
    REQUIRE(app.openFolder(folder));
    REQUIRE(until([&]{return !app.scanning();}));
    REQUIRE(library->rowCount() == 20003);
    qInfo() << "scan_ms" << timer.elapsed();
    sample("scan");
    REQUIRE(until([&]{return app.pendingImageTasks() == 0;}));
    qInfo() << "first_batch_ms" << timer.elapsed();
    sample("first");
    QStringList ids;
    for (const auto &p : library->photos())
        if (p.fileName.startsWith("p")) ids.append(p.id);
    REQUIRE(ids.size() == 20001);
    timer.restart();
    REQUIRE(app.enterReview(ids));
    qInfo() << "start_review_ms" << timer.elapsed();
    sample("queue");
    QTest::qWait(300);
    std::function<QQuickItem *(QQuickItem *)> findCenter = [&](QQuickItem *item) -> QQuickItem * {
        if (item->objectName() == "reviewCenter") return item;
        for (auto *child : item->childItems())
            if (auto *result = findCenter(child)) return result;
        return nullptr;
    };
    auto *center = findCenter(window->contentItem());
    REQUIRE(center);
    QList<double> times;
    for (int i = 1; i <= 50; ++i) {
        timer.restart();
        QTest::keyClick(window, Qt::Key_Right);
        REQUIRE(review->currentPhotoId() == ids.at(i));
        REQUIRE(until([&]{const auto url = app.previewUrl(ids.at(i));
            return !url.isEmpty() && !url.endsWith("?t=0") && center->property("ready").toBool()
                && center->property("pendingSource").toString().isEmpty()
                && center->property("source").toString() == url;}));
        times.append(timer.nsecsElapsed()/1e6);
    }
    std::sort(times.begin(), times.end());
    qInfo() << "key_to_preview_p95_ms" << times.at(47);
    sample("switch50");
    const auto path = library->recordAt(library->rowForId(ids.at(50))).path;
    for (int i = 1; i <= 5; ++i) QTest::keyClick(window, Qt::Key_0 + i);
    library->finishWrites();
    REQUIRE(pixora::XmpMetadata::read(path).rating == 5);
    QTest::keyClick(window, Qt::Key_Escape);
    REQUIRE(!review->active());
    timer.restart();
    REQUIRE(app.resumeReview());
    REQUIRE(review->currentPhotoId() == ids.at(50));
    qInfo() << "resume_ms" << timer.elapsed();
    sample("resume");
    for (int i = 0; i < 25; ++i) QTest::keyClick(window, Qt::Key_Right);
    for (int i = 0; i < 10; ++i) QTest::keyClick(window, Qt::Key_Left);
    REQUIRE(review->currentPhotoId() == ids.at(65));
    REQUIRE(until([&] {
        const auto url = app.previewUrl(ids.at(65));
        return !url.isEmpty() && center->property("ready").toBool()
            && center->property("pendingSource").toString().isEmpty()
            && center->property("source").toString() == url;
    }));
    QTest::keyClick(window, Qt::Key_Escape);
    REQUIRE(!review->active());
    sample("burstExit");
    auto *filter = qobject_cast<pixora::FilterModel *>(app.filtered());
    REQUIRE(filter);
    filter->setSearchText(profile ? "p0001" : "p1587");
    REQUIRE(filter->rowCount() == 10);
    REQUIRE(until([&] {
        for (const auto &id : filter->visibleIds())
            if (app.thumbnailUrl(id).isEmpty()) return false;
        return true;
    }));
    auto click = [&](int row) {
        return QMetaObject::invokeMethod(window, "handlePhotoClick",
                                         Q_ARG(QVariant, QVariant(row)), Q_ARG(QVariant, QVariant(0)));
    };
    REQUIRE(click(0) && library->selectedCount() == 1);
    REQUIRE(click(0) && library->selectedCount() == 0);
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    REQUIRE(library->selectedCount() == 10);
    const auto batch = filter->visiblePhotos(true);
    // v1.7.2 的数字键只支持单张。对比模式统一用菜单绑定的同一批量入口。
    if (profile) REQUIRE(library->setRatingForSelection(4));
    else QTest::keyClick(window, Qt::Key_4);
    REQUIRE(library->setColorForSelection(int(pixora::ColorLabel::Green)));
    const auto out = root.filePath("export");
    REQUIRE(app.exportPhotos(out, false, int(pixora::ConflictPolicy::Skip), 0));
    REQUIRE(QDir(out).entryList(QDir::Files).size() == 10);
    sample("export");
    const auto organized = root.filePath("organized");
    REQUIRE(app.organize(int(pixora::OrganizeRule::ByRating), organized, false,
                         int(pixora::ConflictPolicy::Skip)));
    for (const auto &photo : batch) {
        const auto exported = QDir(out).filePath(photo.fileName);
        REQUIRE(pixora::XmpMetadata::read(exported).rating == 4);
        REQUIRE(pixora::XmpMetadata::read(exported).color == pixora::ColorLabel::Green);
        QFile original(photo.path), copy(organized + "/4星照片/" + photo.fileName);
        REQUIRE(original.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly));
        REQUIRE(original.readAll() == copy.readAll());
    }
    qInfo() << "filtered_export_and_organize" << batch.size();
    sample("batch");
    if (profile) {
        REQUIRE(until([&]{ return !app.scanning() && !app.pendingImageTasks(); }));
        QTest::qWait(500);
        sample("settled");
        review->close();
        sample("closed");
        const auto empty = root.filePath("empty");
        REQUIRE(QDir().mkpath(empty) && app.openFolder(empty));
        REQUIRE(until([&]{ return !app.scanning() && !app.pendingImageTasks(); }));
        QTest::qWait(500);
        sample("empty");
        cache->configure({}, 0, 0);
        QTest::qWait(300);
        sample("flushed");
    }
    QFile status("/proc/self/status");
    if (status.open(QIODevice::ReadOnly))
        for (const auto &line : status.readAll().split('\n'))
            if (line.startsWith("VmHWM")) qInfo() << line;
    return 0;
}
