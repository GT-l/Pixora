#pragma once

#include "Error.h"

#include <QObject>
#include <QSqlDatabase>
#include <QString>

namespace pixora {

// 统一管理所有数据库访问。QML 禁止直接拼接 SQL，全部通过 Repository 层。
class Database final : public QObject
{
    Q_OBJECT
public:
    static Database &instance();

    Error open(const QString &dbPath);          // 打开（必要时建库、迁移）
    bool isOpen() const;
    QString lastError() const;
    QString path() const;

    QSqlDatabase database() const;              // 供 Repository 使用（工作线程自动获得独立连接）
    bool transaction();
    bool commit();
    bool rollback();

    int userVersion() const;
    static int schemaVersion();

private:
    explicit Database(QObject *parent = nullptr);
    Q_DISABLE_COPY(Database)

    Error createSchema();
    Error migrate(int fromVersion);

    QString m_connectionName;
    QString m_path;
    mutable QString m_lastError;   // 工作线程连接失败时也会写入，需 mutable
};

} // namespace pixora
