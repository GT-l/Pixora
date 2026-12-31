#include "ReviewRepository.h"
#include "MetadataStore.h"

namespace pixora {

int ReviewRepository::createSession(const QVector<PhotoRecord> &photos, const QString &sourceFolder, int currentIndex) const
{
    return MetadataStore::instance().createSession(photos, sourceFolder, currentIndex);
}

Error ReviewRepository::saveQueue(int sessionId, const QVector<PhotoRecord> &photos) const
{
    return MetadataStore::instance().saveQueue(sessionId, photos);
}

Error ReviewRepository::updateItemState(int sessionId, const QString &photoId, ReviewState state, int cursor) const
{
    return MetadataStore::instance().updateItemState(sessionId, photoId, state, cursor);
}

Error ReviewRepository::updateProgress(int sessionId, int currentIndex) const
{
    return MetadataStore::instance().updateProgress(sessionId, currentIndex);
}

Error ReviewRepository::finishSession(int sessionId) const
{
    return MetadataStore::instance().finishSession(sessionId);
}

ReviewSession ReviewRepository::activeSession(QVector<PhotoRecord> *photos, QHash<QString, ReviewState> *states) const
{
    return MetadataStore::instance().activeSession(photos, states);
}

ReviewSession ReviewRepository::session(int id) const
{
    return MetadataStore::instance().session(id);
}

QVector<PhotoRecord> ReviewRepository::sessionPhotos(int sessionId) const
{
    return MetadataStore::instance().sessionPhotos(sessionId);
}

QHash<QString, ReviewState> ReviewRepository::sessionStates(int sessionId) const
{
    return MetadataStore::instance().sessionStates(sessionId);
}

int ReviewRepository::sessionCount() const
{
    return MetadataStore::instance().sessionCount();
}

Error ReviewRepository::applyReviewResultToPhotos(int sessionId) const
{
    return MetadataStore::instance().applyReviewResultToPhotos(sessionId);
}

} // namespace pixora
