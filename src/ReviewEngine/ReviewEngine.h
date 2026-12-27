#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QAbstractListModel>
#include <QHash>
#include <QJsonObject>
#include <QVector>

namespace pixora {

// 审阅引擎：C++ 是唯一状态来源（Pending / Kept / Rejected）。
// 职责：审阅会话、审阅队列、当前照片、上一张/下一张、保留、剔除、
// 状态修改、进度、结果、会话持久化与恢复。
//
// 重要语义：
//  - "剔除" 仅从本次审阅队列移除，绝不删除原始文件。
//  - "保留" 是显式状态，与 "未操作" 不同。
//  - 返回上一张允许重新修改审阅结果。
//
// ===== 星标刷新链路（QML 绑定依赖关系，改代码前必读）=====
// QML 侧展示当前照片一律绑定 NOTIFY 驱动的快照属性 currentPhoto，
// 禁止依赖 Q_INVOKABLE 函数快照（photoAt() 调用时机不可控，是"改星不刷新"的历史根因）。
// NOTIFY 依赖链：
//   setRatingForId / setColorForId
//     → dataChanged(RatingRole/ColorRole)      队列模型角色（GridView/ListView 刷新）
//     → ratingsVersionChanged                  兜底广播：QML 侧强制重算含 ratingsVersion 的绑定
//     → cursorChanged                          currentPhoto 快照属性变化（含 rating/colorLabel/state）
//   keep / reject / next / previous / setState → cursorChanged（队列位置或当前照片状态变化）
// 注意：currentPhoto 的值依赖 rating/colorLabel，因此改星/改色"必须"补发 cursorChanged，
// 否则绑定 currentPhoto 的 QML（ReviewMode 中心槽位、顶部文件名）不会刷新。
class ReviewEngine : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY cursorChanged)
    Q_PROPERTY(int total READ total NOTIFY queueChanged)
    Q_PROPERTY(int remaining READ remaining NOTIFY stateChanged)
    Q_PROPERTY(int keptCount READ keptCount NOTIFY stateChanged)
    Q_PROPERTY(int rejectedCount READ rejectedCount NOTIFY stateChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY stateChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(int sessionId READ sessionId NOTIFY activeChanged)
    Q_PROPERTY(QVariantMap currentPhoto READ currentPhoto NOTIFY cursorChanged)
    Q_PROPERTY(bool canResume READ canResume NOTIFY canResumeChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY finishedChanged)
    // 队列内星级/颜色被修改时递增，QML 绑定它强制刷新照片快照
    Q_PROPERTY(int ratingsVersion READ ratingsVersion NOTIFY ratingsVersionChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        PathRole,
        FileNameRole,
        FormatRole,
        StateRole,
        PositionRole,
        RatingRole,
        ColorRole
    };
    Q_ENUM(Roles)

    explicit ReviewEngine(QObject *parent = nullptr);

    // QAbstractListModel: 环绕式视图只访问当前照片附近的有限项
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int currentIndex() const;
    int total() const;
    int remaining() const;
    int keptCount() const;
    int rejectedCount() const;
    int pendingCount() const;
    bool active() const;
    int sessionId() const;
    QVariantMap currentPhoto() const;
    bool canResume() const;
    bool finished() const;
    int ratingsVersion() const { return m_ratingsVersion; }

    Q_INVOKABLE QString currentPhotoId() const;
    // 审阅界面内直接改星级/颜色：更新队列记录（当前照片徽标即时刷新）
    Q_INVOKABLE void setRatingForId(const QString &photoId, int rating);
    Q_INVOKABLE void setColorForId(const QString &photoId, int color);

    Q_INVOKABLE bool start(const QStringList &photoIds, const QString &sourceFolder);
    Q_INVOKABLE bool startAllFromFolder(const QString &folderPath);
    void setUseCompanionRatings(bool value) { m_useCompanionRatings = value; }
    Q_INVOKABLE bool resume();
    Q_INVOKABLE bool continueReview();
    Q_INVOKABLE QStringList idsForState(int state) const;
    QString sourceFolder() const { return m_sourceFolder; }
    Q_INVOKABLE void next();
    Q_INVOKABLE void nextWrapping();   // 到最后一张后回到第一张（「在文件中循环」）
    Q_INVOKABLE void previous();
    Q_INVOKABLE void reject();     // ↑ 剔除当前照片（不删除原始文件）
    Q_INVOKABLE void keep();       // ↓ 明确保留当前照片并前进
    Q_INVOKABLE void setState(int row, int state);
    Q_INVOKABLE bool confirm();    // Enter 确认审阅结果
    Q_INVOKABLE bool exit();       // Escape 退出但保留进度
    Q_INVOKABLE void close();

    Q_INVOKABLE QVariantMap result() const;
    Q_INVOKABLE QVariantMap photoAt(int row) const;
    Q_INVOKABLE int stateAt(int row) const;

    // C++ 侧接口（供测试与 Organize 使用）
    QVector<PhotoRecord> keptPhotos() const;
    QVector<PhotoRecord> rejectedPhotos() const;
    QVector<PhotoRecord> pendingPhotos() const;
    QVector<PhotoRecord> queue() const;

signals:
    void activeChanged();
    void cursorChanged();
    void queueChanged();
    void stateChanged();
    void canResumeChanged();
    void finishedChanged();
    void errorOccurred(const QString &message);
    void reviewConfirmed(const QVariantMap &result);
    void photoRemovedFromQueue(int index);
    // 审阅状态（保留/剔除）变化时广播，AppController 用来同步 PhotoLibrary 主界面
    void photoStateChanged(const QString &photoId, int state);
    void ratingsVersionChanged();

private:
    void loadFromSession(const ReviewSession &session);
    bool persistCursor();
    bool persistState(const QString &photoId, ReviewState state);
    void emitStateChanged(const QModelIndex &index);
    void updateCounters();
    void advanceAfterRemoval(int oldIndex);
    void setActive(bool value);

    QVector<PhotoRecord> m_queue;
    QHash<QString, ReviewState> m_states;
    int m_currentIndex = 0;
    int m_kept = 0;
    int m_rejected = 0;
    int m_pending = 0;
    bool m_active = false;
    bool m_finished = false;
    bool m_useCompanionRatings = false;
    int m_sessionId = 0;
    int m_ratingsVersion = 0;
    QString m_sourceFolder;
};

} // namespace pixora
