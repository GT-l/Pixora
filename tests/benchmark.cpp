#include "ImageCache.h"
#include "MetadataStore.h"
#include "PhotoLibrary.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QThread>
#include <QDebug>

using namespace pixora;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    QVector<PhotoRecord> photos;
    for (int i = 0; i < 20000; ++i) {
        PhotoRecord p;
        p.id = QString::number(i);
        p.fileName = QStringLiteral("DSC_%1.jpg").arg(i);
        p.path = dir.filePath(p.fileName);
        photos.append(p);
    }
    PhotoLibrary library;
    library.setPhotos(photos);
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < 10000; ++i) {
        const int row = (7919 * i) % photos.size();
        if (library.rowForId(photos.at(row).id) != row) return 2;
    }
    qInfo() << "lookup_10k_ms" << timer.nsecsElapsed() / 1e6;

    auto &store = MetadataStore::instance();
    if (store.initialize(dir.path(), {})) return 3;
    const int id = store.createSession(photos.mid(0, 3000), dir.path(), 0);
    if (id <= 0) return 4;
    timer.restart();
    for (int i = 1; i <= 30; ++i)
        if (store.updateProgress(id, i)) return 5;
    qInfo() << "navigate_30_ms" << timer.nsecsElapsed() / 1e6;
    if (store.activeSession().currentIndex != 30) return 6;
    timer.restart();
    for (int i = 1; i <= 30; ++i)
        if (store.updateItemState(id, photos.at(i).id, ReviewState::Kept)) return 7;
    qInfo() << "mark_30_ms" << timer.nsecsElapsed() / 1e6;
    if (store.sessionStates(id).value(QStringLiteral("30")) != ReviewState::Kept) return 8;

    ImageCache cache;
    cache.configure(dir.path());
    QImage source(1024, 768, QImage::Format_RGB32);
    source.fill(Qt::blue);
    const auto &p = photos.first();
    if (!source.save(p.path)) return 9;
    int ready = 0;
    QObject::connect(&cache, &ImageCache::imageReady, &app, [&ready]() { ++ready; });
    cache.requestThumbnail(p, QSize(320, 320));
    timer.restart();
    while (ready == 0 && timer.elapsed() < 5000) {
        app.processEvents();
        QThread::msleep(1);
    }
    if (!ready || !cache.diskCount()) return 10;
    timer.restart();
    for (int i = 0; i < 1000; ++i) cache.requestThumbnail(p, QSize(320, 320));
    qInfo() << "warm_thumbnail_1k_ms" << timer.nsecsElapsed() / 1e6;
    return ready == 1001 ? 0 : 11;
}
