#include <QSet>
#include "ReviewEngine.h"
#include "XmpMetadata.h"
#include "Database.h"
#include "PhotoRepository.h"
#include "ReviewRepository.h"

#include <QJsonObject>

namespace pixora {

ReviewEngine::ReviewEngine(QObject *parent) : QAbstractListModel(parent) {}

int ReviewEngine::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_queue.size();
}

QVariant ReviewEngine::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_queue.size())
        return QVariant();
    const PhotoRecord &p = m_queue.at(index.row());
    switch (role) {
    case IdRole:       return p.id;
    case PathRole:     return p.path;
    case FileNameRole: return p.fileName;
    case FormatRole:   return p.format;
    case StateRole:    return static_cast<int>(m_states.value(p.id, ReviewState::Pending));
    case PositionRole: return index.row();
    case RatingRole:   return p.rating;
    case ColorRole:    return static_cast<int>(p.colorLabel);
    default:           return QVariant();
    }
}

QHash<int, QByteArray> ReviewEngine::roleNames() const
{
    return {
        { IdRole, "photoId" }, { PathRole, "path" }, { FileNameRole, "fileName" },
        { FormatRole, "format" }, { StateRole, "state" }, { PositionRole, "position" },
        { RatingRole, "rating" }, { ColorRole, "colorLabel" }
    };
}

int ReviewEngine::currentIndex() const { return m_currentIndex; }
int ReviewEngine::total() const { return m_queue.size(); }
int ReviewEngine::remaining() const { return pendingCount(); }
int ReviewEngine::keptCount() const { return m_kept; }
int ReviewEngine::rejectedCount() const { return m_rejected; }
int ReviewEngine::pendingCount() const { return m_pending; }
bool ReviewEngine::active() const { return m_active; }
int ReviewEngine::sessionId() const { return m_sessionId; }
bool ReviewEngine::finished() const { return m_finished; }

bool ReviewEngine::canResume() const
{
    if (!Database::instance().isOpen()) return false;
    const ReviewSession s = ReviewRepository().activeSession();
    return s.id > 0 && !s.finished && s.total > 0;
}

QVariantMap ReviewEngine::currentPhoto() const
{
    QVariantMap map;
    if (m_currentIndex < 0 || m_currentIndex >= m_queue.size()) return map;
    const PhotoRecord &p = m_queue.at(m_currentIndex);
    map = p.toJson().toVariantMap();
    map.insert(QStringLiteral("state"), static_cast<int>(m_states.value(p.id, ReviewState::Pending)));
    map.insert(QStringLiteral("position"), m_currentIndex);
    return map;
}

void ReviewEngine::setActive(bool value)
{
    if (m_active == value) return;
    m_active = value;
    emit activeChanged();
}

void ReviewEngine::updateCounters()
{
    // 统计基于全部状态（含已剔除并移出队列的照片），不能只遍历当前队列
    m_kept = m_rejected = m_pending = 0;
    for (auto it = m_states.constBegin(); it != m_states.constEnd(); ++it) {
        switch (it.value()) {
        case ReviewState::Kept: ++m_kept; break;
        case ReviewState::Rejected: ++m_rejected; break;
        case ReviewState::Pending: ++m_pending; break;
        }
    }
    emit stateChanged();
    emit queueChanged();
}

bool ReviewEngine::start(const QStringList &photoIds, const QString &sourceFolder)
{
    if (photoIds.isEmpty()) {
        emit errorOccurred(QStringLiteral("请先选择要审阅的照片"));
        return false;
    }
    PhotoRepository repo;
    QVector<PhotoRecord> photos;
    QSet<QString> seen;
    for (const QString &id : photoIds) {
        if (seen.contains(id)) continue;
        seen.insert(id);
        PhotoRecord p = repo.findById(id);
        if (m_useCompanionRatings && !p.companionPath.isEmpty())
            p.rating = XmpMetadata::read(p.companionPath).rating;
        if (!p.id.isEmpty()) photos.push_back(p);
    }
    if (photos.isEmpty()) {
        emit errorOccurred(QStringLiteral("未找到所选照片，请重新打开文件夹"));
        return false;
    }

    beginResetModel();
    m_queue = photos;
    m_states.clear();
    for (const PhotoRecord &p : photos) m_states.insert(p.id, p.reviewState);
    m_currentIndex = 0;
    m_finished = false;
    endResetModel();

    ReviewRepository sessions;
    m_sessionId = sessions.createSession(photos, sourceFolder, 0);
    if (m_sessionId <= 0) {
        emit errorOccurred(QStringLiteral("无法创建审阅会话，请检查数据库"));
        return false;
    }
    m_sourceFolder = sourceFolder;
    setActive(true);
    updateCounters();
    emit cursorChanged();
    emit canResumeChanged();
    return true;
}

bool ReviewEngine::startAllFromFolder(const QString &folderPath)
{
    PhotoRepository repo;
    const QVector<PhotoRecord> photos = repo.byFolder(folderPath);
    QStringList ids;
    for (const PhotoRecord &p : photos) ids << p.id;
    return start(ids, folderPath);
}

bool ReviewEngine::resume()
{
    ReviewRepository sessions;
    const ReviewSession s = sessions.activeSession();
    if (s.id <= 0) {
        emit errorOccurred(QStringLiteral("没有可恢复的审阅会话"));
        return false;
    }
    loadFromSession(s);
    return true;
}

void ReviewEngine::loadFromSession(const ReviewSession &session)
{
    ReviewRepository sessions;
    const QVector<PhotoRecord> photos = sessions.sessionPhotos(session.id);
    beginResetModel();
    m_states = sessions.sessionStates(session.id);
    m_queue.clear();
    PhotoRepository repo;
    QVector<PhotoRecord> missing;
    for (const auto &photo : photos)
        if (repo.findById(photo.id).id.isEmpty()) missing.append(photo);
    // 重启后内存索引可能为空，先从文件恢复当前评级和颜色。
    if (!missing.isEmpty()) repo.upsertBatch(missing);
    for (const auto &photo : photos) {
        if (m_states.value(photo.id) == ReviewState::Rejected) continue;
        auto current = repo.findById(photo.id);
        if (m_useCompanionRatings && !current.companionPath.isEmpty())
            current.rating = XmpMetadata::read(current.companionPath).rating;
        m_queue.append(current);
    }
    m_currentIndex = qBound(0, session.currentIndex, qMax(0, m_queue.size() - 1));
    m_sessionId = session.id;
    m_sourceFolder = session.sourceFolder;
    m_finished = session.finished;
    endResetModel();
    setActive(true);
    updateCounters();
    emit cursorChanged();
}

bool ReviewEngine::continueReview()
{
    if (!m_finished) return false;
    QStringList ids;
    for (const auto &photo : m_queue)
        if (m_states.value(photo.id) != ReviewState::Rejected) ids.append(photo.id);
    return start(ids, m_sourceFolder);
}

QStringList ReviewEngine::idsForState(int state) const
{
    return m_states.keys(static_cast<ReviewState>(state));
}

void ReviewEngine::next()
{
    if (m_queue.isEmpty() || m_currentIndex >= m_queue.size() - 1) return;
    ++m_currentIndex;
    persistCursor();
    emit cursorChanged();
}

void ReviewEngine::nextWrapping()
{
    if (m_queue.isEmpty()) return;
    m_currentIndex = (m_currentIndex + 1) % m_queue.size();
    persistCursor();
    emit cursorChanged();
}

void ReviewEngine::previous()
{
    if (m_queue.isEmpty() || m_currentIndex <= 0) return;
    --m_currentIndex;
    persistCursor();
    emit cursorChanged();
}

bool ReviewEngine::persistCursor()
{
    if (m_finished || m_sessionId <= 0) return true;
    const auto error = ReviewRepository().updateProgress(m_sessionId, m_currentIndex);
    if (error) emit errorOccurred(error.message());
    return !error;
}

bool ReviewEngine::persistState(const QString &photoId, ReviewState state)
{
    if (m_finished || m_sessionId <= 0) return false;
    const auto previous = m_states.value(photoId, ReviewState::Pending);
    if (previous == state) return true;
    const auto error = ReviewRepository().updateItemState(m_sessionId, photoId, state);
    if (error) {
        emit errorOccurred(error.message());
        return false;
    }
    // 会话先持久化。若照片暂不可写，确认时会再尝试同步 XMP。
    const auto xmpError = PhotoRepository().setReviewState(photoId, state);
    if (xmpError) emit errorOccurred(xmpError.message());
    auto count = [this](ReviewState value) -> int & {
        if (value == ReviewState::Kept) return m_kept;
        if (value == ReviewState::Rejected) return m_rejected;
        return m_pending;
    };
    --count(previous);
    ++count(state);
    m_states.insert(photoId, state);
    emit photoStateChanged(photoId, static_cast<int>(state));
    return true;
}

QString ReviewEngine::currentPhotoId() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_queue.size()) return QString();
    return m_queue.at(m_currentIndex).id;
}

void ReviewEngine::setRatingForId(const QString &photoId, int rating)
{
    if (photoId.isEmpty()) return;
    const int value = qBound(0, rating, 5);
    bool changed = false;
    bool currentAffected = false;
    for (int row = 0; row < m_queue.size(); ++row) {
        if (m_queue.at(row).id != photoId) continue;
        if (m_queue[row].rating == value) return;   // 值未变：不打扰任何绑定
        m_queue[row].rating = value;
        emit dataChanged(index(row), index(row), { RatingRole });
        changed = true;
        currentAffected = (row == m_currentIndex);
        break;
    }
    if (!changed) return;
    ++m_ratingsVersion;
    emit ratingsVersionChanged();
    // 星标刷新链路（见 ReviewEngine.h 文件头）：currentPhoto 快照包含 rating，
    // 改"当前照片"星级必须补发 cursorChanged，否则绑定 currentPhoto 的 QML
    // （中心槽位星级、顶部文件名等）收不到通知，出现"改星后星级 Row 不刷新"。
    // 非当前照片：currentPhoto 值未变，只递增 ratingsVersion 供侧面槽位徽章刷新。
    if (currentAffected) emit cursorChanged();
}

void ReviewEngine::setColorForId(const QString &photoId, int color)
{
    if (photoId.isEmpty()) return;
    const auto label = static_cast<ColorLabel>(qBound(0, color, 6));
    bool changed = false;
    bool currentAffected = false;
    for (int row = 0; row < m_queue.size(); ++row) {
        if (m_queue.at(row).id != photoId) continue;
        if (m_queue[row].colorLabel == label) return;
        m_queue[row].colorLabel = label;
        emit dataChanged(index(row), index(row), { ColorRole });
        changed = true;
        currentAffected = (row == m_currentIndex);
        break;
    }
    if (!changed) return;
    ++m_ratingsVersion;
    emit ratingsVersionChanged();
    if (currentAffected) emit cursorChanged();   // 同 setRatingForId：仅当前照片受影响时广播
}

void ReviewEngine::emitStateChanged(const QModelIndex &index)
{
    if (!index.isValid()) return;
    emit dataChanged(index, index, { StateRole });
    emit stateChanged();
}

void ReviewEngine::keep()
{
    if (m_currentIndex < 0 || m_currentIndex >= m_queue.size()) return;
    const QString id = m_queue.at(m_currentIndex).id;
    if (!persistState(id, ReviewState::Kept)) return;
    emitStateChanged(index(m_currentIndex));
    // 保留后自动前进；已是最后一张则停在原地，由用户点确认
    if (m_currentIndex < m_queue.size() - 1) {
        ++m_currentIndex;
        persistCursor();
        emit cursorChanged();
    }
}

void ReviewEngine::reject()
{
    if (m_currentIndex < 0 || m_currentIndex >= m_queue.size()) return;
    const int oldIndex = m_currentIndex;
    const QString id = m_queue.at(oldIndex).id;

    // 剔除 = 从审阅队列移除，并在 photos 表记录状态；绝不删除原始文件
    if (!persistState(id, ReviewState::Rejected)) return;
    beginRemoveRows(QModelIndex(), oldIndex, oldIndex);
    m_queue.removeAt(oldIndex);
    endRemoveRows();

    emit photoRemovedFromQueue(oldIndex);
    advanceAfterRemoval(oldIndex);
    emit stateChanged();
    emit queueChanged();
}

void ReviewEngine::advanceAfterRemoval(int oldIndex)
{
    if (m_queue.isEmpty()) {
        m_currentIndex = 0;
        emit cursorChanged();
        return;
    }
    // 剔除后优先切到下一张，否则切到上一张
    if (oldIndex >= m_queue.size())
        m_currentIndex = m_queue.size() - 1;
    else
        m_currentIndex = oldIndex;
    persistCursor();
    emit cursorChanged();
}

void ReviewEngine::setState(int row, int state)
{
    if (row < 0 || row >= m_queue.size()) return;
    const ReviewState s = static_cast<ReviewState>(qBound(0, state, 2));
    const QString id = m_queue.at(row).id;
    if (!persistState(id, s)) return;
    emitStateChanged(index(row));
    if (row == m_currentIndex) emit cursorChanged();  // 刷新界面上的星级/标签
}

bool ReviewEngine::confirm()
{
    if (m_sessionId <= 0) return false;
    ReviewRepository sessions;
    Error err = sessions.applyReviewResultToPhotos(m_sessionId);
    if (err) { emit errorOccurred(err.message()); return false; }
    err = sessions.finishSession(m_sessionId);
    if (err) { emit errorOccurred(err.message()); return false; }
    m_finished = true;
    emit finishedChanged();
    emit canResumeChanged();
    emit reviewConfirmed(result());
    return true;
}

bool ReviewEngine::exit()
{
    // Escape：退出审阅但保留进度；不删除任何原始照片
    if (!persistCursor()) return false;
    setActive(false);
    emit canResumeChanged();
    return true;
}

void ReviewEngine::close()
{
    setActive(false);
    beginResetModel();
    m_queue.clear();
    m_states.clear();
    m_currentIndex = 0;
    endResetModel();
    updateCounters();
    emit cursorChanged();
}

QVariantMap ReviewEngine::photoAt(int row) const
{
    QVariantMap map;
    if (row < 0 || row >= m_queue.size()) return map;
    const PhotoRecord &p = m_queue.at(row);
    map = p.toJson().toVariantMap();
    map.insert(QStringLiteral("state"), static_cast<int>(m_states.value(p.id, ReviewState::Pending)));
    map.insert(QStringLiteral("position"), row);
    return map;
}

int ReviewEngine::stateAt(int row) const
{
    if (row < 0 || row >= m_queue.size()) return 0;
    return static_cast<int>(m_states.value(m_queue.at(row).id, ReviewState::Pending));
}

QVariantMap ReviewEngine::result() const
{
    QVariantMap r;
    r.insert(QStringLiteral("total"), m_states.size());
    r.insert(QStringLiteral("remaining"), m_kept + m_pending);
    r.insert(QStringLiteral("kept"), m_kept);
    r.insert(QStringLiteral("rejected"), m_rejected);
    r.insert(QStringLiteral("pending"), m_pending);
    r.insert(QStringLiteral("sessionId"), m_sessionId);
    return r;
}

QVector<PhotoRecord> ReviewEngine::keptPhotos() const
{
    QVector<PhotoRecord> out;
    for (const PhotoRecord &p : m_queue)
        if (m_states.value(p.id, ReviewState::Pending) == ReviewState::Kept) out.push_back(p);
    return out;
}

QVector<PhotoRecord> ReviewEngine::rejectedPhotos() const
{
    QVector<PhotoRecord> out;
    PhotoRepository repo;
    for (const auto &id : idsForState(int(ReviewState::Rejected))) {
        const auto photo = repo.findById(id);
        if (!photo.id.isEmpty()) out.append(photo);
    }
    return out;
}

QVector<PhotoRecord> ReviewEngine::pendingPhotos() const
{
    QVector<PhotoRecord> out;
    for (const PhotoRecord &p : m_queue)
        if (m_states.value(p.id, ReviewState::Pending) == ReviewState::Pending) out.push_back(p);
    return out;
}

QVector<PhotoRecord> ReviewEngine::queue() const { return m_queue; }

} // namespace pixora
