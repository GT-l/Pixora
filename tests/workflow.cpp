#include <QScopeGuard>
#include "AppController.h"
#include "PhotoLibrary.h"
#include "ReviewEngine.h"
#include "SystemIconProvider.h"
#include "XmpMetadata.h"
#include <QGuiApplication>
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
    engine.addImageProvider("pixora", app.previewProvider());
    engine.addImageProvider("sysicons", new pixora::SystemIconProvider());
    engine.load(QUrl("qrc:/qml/main.qml"));
    REQUIRE(!engine.rootObjects().isEmpty());
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto *library = qobject_cast<pixora::PhotoLibrary *>(app.photos());
    auto *review = qobject_cast<pixora::ReviewEngine *>(app.review());
    REQUIRE(window && library && review);
    QElapsedTimer timer;
    timer.start();
    REQUIRE(app.openFolder(folder));
    REQUIRE(app.openFolder(root.path()));
    REQUIRE(app.openFolder(folder));
    REQUIRE(until([&]{return !app.scanning();}));
    REQUIRE(library->rowCount() == 20003);
    qInfo() << "scan_ms" << timer.elapsed();
    REQUIRE(until([&]{return app.pendingImageTasks() == 0;}));
    qInfo() << "first_batch_ms" << timer.elapsed();
    QStringList ids;
    for (const auto &p : library->photos())
        if (p.fileName.startsWith("p")) ids.append(p.id);
    REQUIRE(ids.size() == 20001);
    timer.restart();
    REQUIRE(app.enterReview(ids));
    qInfo() << "start_review_ms" << timer.elapsed();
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
    QFile status("/proc/self/status");
    if (status.open(QIODevice::ReadOnly))
        for (const auto &line : status.readAll().split('\n'))
            if (line.startsWith("VmHWM")) qInfo() << line;
    return 0;
}
