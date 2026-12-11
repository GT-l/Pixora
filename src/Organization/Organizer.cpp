#include "Organizer.h"
#include "FileOperations.h"
#include "OperationRepository.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>

namespace pixora {

Organizer::Organizer(QObject *parent) : QObject(parent) {}

QString Organizer::ruleFolderName(OrganizeRule rule, int bucket)
{
    switch (rule) {
    case OrganizeRule::ByRating:
        return bucket == 0 ? QStringLiteral("未评级照片") : QStringLiteral("%1星照片").arg(bucket);
    case OrganizeRule::ByColorLabel:
        return bucket == 0 ? QStringLiteral("无标签") : colorLabelName(static_cast<ColorLabel>(bucket));
    case OrganizeRule::ByReviewResult:
        return bucket == 0 ? QStringLiteral("已保留照片")
             : bucket == 1 ? QStringLiteral("已剔除照片")
                           : QStringLiteral("待审阅照片");
    case OrganizeRule::Custom:
    default:
        return QStringLiteral("自定义分类");
    }
}

QVector<QPair<int, QString>> Organizer::bucketsFor(OrganizeRule rule)
{
    QVector<QPair<int, QString>> result;
    switch (rule) {
    case OrganizeRule::ByRating:
        for (int i = 0; i <= 5; ++i) result.push_back({ i, ruleFolderName(rule, i) });
        break;
    case OrganizeRule::ByColorLabel:
        for (int i = 0; i <= 6; ++i) result.push_back({ i, ruleFolderName(rule, i) });
        break;
    case OrganizeRule::ByReviewResult:
        for (int i = 0; i <= 2; ++i) result.push_back({ i, ruleFolderName(rule, i) });
        break;
    case OrganizeRule::Custom:
        result.push_back({ 0, QStringLiteral("自定义分类") });
        break;
    }
    return result;
}

static int bucketOf(const PhotoRecord &p, OrganizeRule rule)
{
    switch (rule) {
    case OrganizeRule::ByRating:       return p.rating;
    case OrganizeRule::ByColorLabel:   return static_cast<int>(p.colorLabel);
    case OrganizeRule::ByReviewResult: return static_cast<int>(p.reviewState);
    case OrganizeRule::Custom:         return 0;
    }
    return 0;
}

QJsonArray Organizer::preview(OrganizeRule rule, const QVector<PhotoRecord> &photos,
                              const QString &baseDir) const
{
    QJsonArray result;
    const auto buckets = bucketsFor(rule);
    QHash<int, int> counts;
    for (const PhotoRecord &p : photos) ++counts[bucketOf(p, rule)];

    for (const auto &bucket : buckets) {
        const QString targetDir = QDir(baseDir).filePath(bucket.second);
        int conflicts = 0;
        for (const PhotoRecord &p : photos) {
            if (bucketOf(p, rule) != bucket.first) continue;
            if (QFile::exists(QDir(targetDir).filePath(p.fileName))) ++conflicts;
        }
        QJsonObject o;
        o.insert(QStringLiteral("bucket"), bucket.first);
        o.insert(QStringLiteral("category"), bucket.second);
        o.insert(QStringLiteral("targetDir"), targetDir);
        o.insert(QStringLiteral("count"), counts.value(bucket.first, 0));
        o.insert(QStringLiteral("conflicts"), conflicts);
        result.push_back(o);
    }
    return result;
}

OrganizeReport Organizer::execute(OrganizeRule rule, const QVector<PhotoRecord> &photos,
                                  const QString &baseDir, bool move, ConflictPolicy policy,
                                  PairFileTarget target) const
{
    OrganizeReport report;
    FileOperations ops;
    OperationRepository history;
    const int total = photos.size();
    int done = 0;

    for (const PhotoRecord &p : photos) {
        const QString category = ruleFolderName(rule, bucketOf(p, rule));
        const QString targetDir = QDir(baseDir).filePath(category);
        QDir().mkpath(targetDir);
        // 协同处理的目标选择：默认主文件+伴生；仅 RAW 时跳过主文件，仅 JPG 时跳过伴生。
        const bool processMain = target != PairFileTarget::CompanionOnly;
        const bool wantCompanion = !p.companionPath.isEmpty()
                                      && target != PairFileTarget::MainOnly;
        if (processMain) {
            const QString targetPath = QDir(targetDir).filePath(p.fileName);
            const FileOpResult r = move ? ops.move(p.path, targetPath, policy)
                                        : ops.copy(p.path, targetPath, policy);
            if (r.ok && r.error == QStringLiteral("skipped:exists")) {
                ++report.skipped;
            } else if (r.ok) {
                ++report.succeeded;
                if (r.target != targetPath) ++report.renamed;   // 自动重命名
                history.log(move ? QStringLiteral("move") : QStringLiteral("copy"), p.path, r.target, true);
            } else {
                ++report.failed;
                report.failures << QStringLiteral("%1: %2").arg(p.fileName, r.error);
                history.log(move ? QStringLiteral("move") : QStringLiteral("copy"), p.path, targetPath, false, r.error);
            }
        }
        ++done;
        emitProgress(done, total);

        if (wantCompanion)
            processCompanion(p, targetDir, move, policy, ops, history, report);
    }
    return report;
}

void Organizer::processCompanion(const PhotoRecord &p, const QString &targetDir,
                                 bool move, ConflictPolicy policy,
                                 FileOperations &ops, OperationRepository &history,
                                 OrganizeReport &report) const
{
    const QFileInfo companionFi(p.companionPath);
    const QString target = QDir(targetDir).filePath(companionFi.fileName());
    const FileOpResult r = move ? ops.move(p.companionPath, target, policy)
                                : ops.copy(p.companionPath, target, policy);
    if (r.ok && r.error == QStringLiteral("skipped:exists")) {
        ++report.skipped;
    } else if (r.ok) {
        ++report.succeeded;
        if (r.target != target) ++report.renamed;
        history.log(move ? QStringLiteral("move") : QStringLiteral("copy"),
                    p.companionPath, r.target, true);
    } else {
        ++report.failed;
        report.failures << QStringLiteral("%1: %2").arg(companionFi.fileName(), r.error);
        history.log(move ? QStringLiteral("move") : QStringLiteral("copy"),
                    p.companionPath, target, false, r.error);
    }
}

OrganizeReport Organizer::organizeCustom(const QString &categoryName, const QVector<PhotoRecord> &photos,
                                         const QString &baseDir, bool move, ConflictPolicy policy,
                                         PairFileTarget target) const
{
    OrganizeReport report;
    FileOperations ops;
    OperationRepository history;
    const QString safeName = categoryName.trimmed().isEmpty() ? QStringLiteral("自定义分类") : categoryName.trimmed();
    const QString targetDir = QDir(baseDir).filePath(safeName);
    QDir().mkpath(targetDir);
    int done = 0;
    for (const PhotoRecord &p : photos) {
        const bool processMain = target != PairFileTarget::CompanionOnly;
        const bool wantCompanion = !p.companionPath.isEmpty()
                                      && target != PairFileTarget::MainOnly;
        if (processMain) {
            const QString targetPath = QDir(targetDir).filePath(p.fileName);
            const FileOpResult r = move ? ops.move(p.path, targetPath, policy)
                                        : ops.copy(p.path, targetPath, policy);
            if (r.ok && r.error == QStringLiteral("skipped:exists")) {
                ++report.skipped;
            } else if (r.ok) {
                ++report.succeeded;
                if (r.target != targetPath) ++report.renamed;
                history.log(move ? QStringLiteral("move") : QStringLiteral("copy"), p.path, r.target, true);
            } else {
                ++report.failed;
                report.failures << QStringLiteral("%1: %2").arg(p.fileName, r.error);
                history.log(QStringLiteral("custom"), p.path, targetPath, false, r.error);
            }
        }
        emitProgress(++done, photos.size());
        if (wantCompanion)
            processCompanion(p, targetDir, move, policy, ops, history, report);
    }
    return report;
}

OrganizeReport Organizer::exportTo(const QString &targetDir, const QVector<PhotoRecord> &photos,
                                   bool move, ConflictPolicy policy,
                                   PairFileTarget target) const
{
    OrganizeReport report;
    if (targetDir.trimmed().isEmpty()) {
        report.failed = photos.size();
        report.failures << QStringLiteral("目标文件夹为空");
        return report;
    }
    FileOperations ops;
    OperationRepository history;
    QDir().mkpath(targetDir);
    int done = 0;
    for (const PhotoRecord &p : photos) {
        const bool processMain = target != PairFileTarget::CompanionOnly;
        const bool wantCompanion = !p.companionPath.isEmpty()
                                      && target != PairFileTarget::MainOnly;
        if (processMain) {
            const QString targetPath = QDir(targetDir).filePath(p.fileName);
            const FileOpResult r = move ? ops.move(p.path, targetPath, policy)
                                        : ops.copy(p.path, targetPath, policy);
            if (r.ok && r.error == QStringLiteral("skipped:exists")) {
                ++report.skipped;
            } else if (r.ok) {
                ++report.succeeded;
                if (r.target != targetPath) ++report.renamed;
                history.log(move ? QStringLiteral("export-move") : QStringLiteral("export-copy"),
                            p.path, r.target, true);
            } else {
                ++report.failed;
                report.failures << QStringLiteral("%1: %2").arg(p.fileName, r.error);
                history.log(move ? QStringLiteral("export-move") : QStringLiteral("export-copy"),
                            p.path, targetPath, false, r.error);
            }
        }
        emitProgress(++done, photos.size());
        if (wantCompanion)
            processCompanion(p, targetDir, move, policy, ops, history, report);
    }
    return report;
}

void Organizer::emitProgress(int done, int total) const
{
    // signal 在 const 成员中通过 const_cast 发出（signal 本身不改变对象状态）
    const_cast<Organizer *>(this)->progress(done, total);
}

QJsonArray Organizer::history(int limit) const
{
    QJsonArray result;
    const auto entries = OperationRepository().recent(limit);
    for (const QJsonObject &o : entries) result.push_back(o);
    return result;
}

} // namespace pixora
