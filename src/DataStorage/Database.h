#pragma once

#include "Error.h"

#include <QObject>
#include <QString>

namespace pixora {

// 兼容层：v1.6 起程序不再使用数据库。
// open() 只负责初始化无库元数据存储，并在存在旧 pixora.sqlite3 时做一次性迁移 + 清理。
// 保留类名与 API 是为了让既有调用点平滑过渡；内部已无 QSqlDatabase 连接。
class Database final : public QObject
{
    Q_OBJECT
public:
    static Database &instance();

    Error open(const QString &legacyDbPath);
    bool isOpen() const;
    QString lastError() const;
    QString path() const;

    int userVersion() const;
    static int schemaVersion();

private:
    explicit Database(QObject *parent = nullptr);
    Q_DISABLE_COPY(Database)

    QString m_path;
    QString m_lastError;
    bool m_opened = false;
};

} // namespace pixora
