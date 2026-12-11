#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QJsonArray>
#include <QObject>

namespace pixora {

class FileOperations;
class OperationRepository;

// 分类整理：按星级/颜色标签/审阅结果/自定义规则分类到文件夹。
// 默认复制（不默认移动），禁止静默覆盖，保留操作历史。
class Organizer : public QObject
{
    Q_OBJECT
public:
    explicit Organizer(QObject *parent = nullptr);

    // 预演：返回每个分类的名称、目标路径、照片数量、重名数量
    QJsonArray preview(OrganizeRule rule, const QVector<PhotoRecord> &photos,
                       const QString &baseDir) const;

    // 执行：返回成功/失败/跳过/重命名统计
    OrganizeReport execute(OrganizeRule rule, const QVector<PhotoRecord> &photos,
                           const QString &baseDir, bool move,
                           ConflictPolicy policy = ConflictPolicy::AutoRename,
                           PairFileTarget target = PairFileTarget::Both) const;

    // 自定义分类：把指定照片归入自定义名称文件夹
    OrganizeReport organizeCustom(const QString &categoryName, const QVector<PhotoRecord> &photos,
                                  const QString &baseDir, bool move,
                                  ConflictPolicy policy = ConflictPolicy::AutoRename,
                                  PairFileTarget target = PairFileTarget::Both) const;

    // 导出：把指定照片直接复制/移动到目标目录本身，不建任何分类子目录。
    // 与 organizeCustom 的区别就在这里——导出要的是「原样搬过去」，
    // 分类整理要的是「按标记分桶」。伴生 RAW 同样同步处理。
    OrganizeReport exportTo(const QString &targetDir, const QVector<PhotoRecord> &photos,
                            bool move,
                            ConflictPolicy policy = ConflictPolicy::AutoRename,
                            PairFileTarget target = PairFileTarget::Both) const;

    QJsonArray history(int limit = 50) const;

    void emitProgress(int done, int total) const;

    // 协同处理：伴生文件（同名 RAW）与主文件同步操作
    void processCompanion(const PhotoRecord &p, const QString &targetDir,
                          bool move, ConflictPolicy policy,
                          FileOperations &ops, OperationRepository &history,
                          OrganizeReport &report) const;

    static QString ruleFolderName(OrganizeRule rule, int bucket);
    static QVector<QPair<int, QString>> bucketsFor(OrganizeRule rule);

signals:
    void progress(int done, int total);
};

} // namespace pixora
