#include "OperationRepository.h"
#include "Database.h"

#include <QSqlError>
#include <QSqlQuery>

namespace pixora {

Error OperationRepository::log(const QString &kind, const QString &source, const QString &target,
                               bool success, const QString &error) const
{
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "INSERT INTO operation_history (kind, source, target, success, error, created_at) "
        "VALUES (:kind, :src, :dst, :ok, :err, :now)"));
    q.bindValue(QStringLiteral(":kind"), kind);
    q.bindValue(QStringLiteral(":src"), source);
    q.bindValue(QStringLiteral(":dst"), target);
    q.bindValue(QStringLiteral(":ok"), success ? 1 : 0);
    q.bindValue(QStringLiteral(":err"), error);
    q.bindValue(QStringLiteral(":now"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!q.exec()) return Error::db(q.lastError().text());
    return Error::ok();
}

QVector<QJsonObject> OperationRepository::recent(int limit) const
{
    QVector<QJsonObject> result;
    QSqlQuery q(Database::instance().database());
    q.prepare(QStringLiteral(
        "SELECT id, kind, source, target, success, error, created_at "
        "FROM operation_history ORDER BY id DESC LIMIT :lim"));
    q.bindValue(QStringLiteral(":lim"), qBound(1, limit, 500));
    if (q.exec()) {
        while (q.next()) {
            QJsonObject o;
            o.insert(QStringLiteral("id"), q.value(0).toInt());
            o.insert(QStringLiteral("kind"), q.value(1).toString());
            o.insert(QStringLiteral("source"), q.value(2).toString());
            o.insert(QStringLiteral("target"), q.value(3).toString());
            o.insert(QStringLiteral("success"), q.value(4).toBool());
            o.insert(QStringLiteral("error"), q.value(5).toString());
            o.insert(QStringLiteral("createdAt"), q.value(6).toString());
            result.push_back(o);
        }
    }
    return result;
}

int OperationRepository::count() const
{
    QSqlQuery q(Database::instance().database());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM operation_history")) && q.next())
        return q.value(0).toInt();
    return 0;
}

} // namespace pixora
