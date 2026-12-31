#pragma once

#include <QThreadPool>

#include "Error.h"
#include "PixoraTypes.h"

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QVector>
#include <functional>

namespace pixora {

class PhotoRepository;   // 前置声明：persistFieldAsync 回调签名使用，避免头文件互相依赖

// 照片列表模型：为列表视图/缩略图视图提供统一数据。
// 评级、颜色标签通过 Repository 持久化；C++ 维护唯一业务状态。
class PhotoLibrary : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY photosChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        PathRole,
        FileNameRole,
        FormatRole,
        FileSizeRole,
        WidthRole,
        HeightRole,
        ModifiedRole,
        CapturedRole,
        RatingRole,
        ColorRole,
        ReviewStateRole,
        SelectedRole,
        CompanionPathRole,
        CompanionFormatRole
    };
    Q_ENUM(Roles)

    explicit PhotoLibrary(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void setPhotos(const QVector<PhotoRecord> &photos);
    Q_INVOKABLE QVariantMap photoAt(int row) const;
    Q_INVOKABLE int rowForId(const QString &id) const;
    Q_INVOKABLE QStringList selectedIds() const;
    Q_INVOKABLE bool isSelected(int row) const;
    Q_INVOKABLE QVector<int> selectedRows() const;
    int selectedCount() const { return m_selected.size(); }
    void replaceSelection(const QSet<int> &rows);
    quint64 editRevision() const { return m_editRevision; }
    bool hasPendingWrites() const { return m_writes.activeThreadCount() > 0; }
    bool finishWrites() {
        m_writes.waitForDone();
        return m_failedFields.isEmpty();
    }
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void toggleSelection(int row);
    Q_INVOKABLE void selectRange(int fromRow, int toRow);
    Q_INVOKABLE bool setRatingForSelection(int rating);
    Q_INVOKABLE bool setColorForSelection(int color);
    Q_INVOKABLE bool setRatingForRow(int row, int rating);
    Q_INVOKABLE bool setColorForRow(int row, int color);
    Q_INVOKABLE void selectIds(const QStringList &ids);
    Q_INVOKABLE void selectByReviewState(int state);
    Q_INVOKABLE void refreshFromDatabase();

    // 审阅模式改状态（保留/剔除）后由 AppController 调用，同步主界面模型
    void applyReviewState(const QString &photoId, int state);
    // 尺寸回填：扫描时拿不到、后续由文件头解析成功时补上，界面立即刷新。
    void applyPixelSize(const QString &photoId, int width, int height);

    QVector<PhotoRecord> photos() const;
    const PhotoRecord &recordAt(int row) const { return m_photos.at(row); }

signals:
    void photosChanged();
    void selectionChanged();
    void errorOccurred(const QString &message);

public:
    // 供 AppController 在审阅联动时直接调用（行内更新 + 持久化 + dataChanged）
    void applyRating(int row, int rating);
    void applyColor(int row, int color);

    // 协同处理的目标范围（0=主+伴生，1=仅主文件 JPG，2=仅伴生 RAW），
    // 由 AppController 的设置项下发；只影响写入目标，不改变模型行结构。
    void setPairTarget(int target) { m_pairTarget = qBound(0, target, 2); }

private:
    // D1：把单条字段写库（rating/colorLabel）放到 QtConcurrent 工作线程，
    // 完成后在 GUI 线程检查结果；失败走 errorOccurred
    void persistFieldAsync(const QString &photoId, int role,
                           const std::function<Error(PhotoRepository &, const QString &)> &write);

    bool markSelection(int role, int value);
    bool m_batchMarking = false;
    void rebuildRows();
    QHash<QString, int> m_rows;
    quint64 m_editRevision = 0;
    // 串行工作线程修改，主线程仅在等待全部写入后访问。线程池先于集合析构。
    QSet<QPair<QString, int>> m_failedFields;
    QThreadPool m_writes;
    QVector<PhotoRecord> m_photos;
    QSet<int> m_selected;
    int m_lastSelectedRow = -1;
    int m_pairTarget = 0;
};

} // namespace pixora
