#include "Database.h"
#include "MetadataStore.h"

#include <QDir>
#include <QFileInfo>

namespace pixora {

Database::Database(QObject *parent) : QObject(parent) {}

Database &Database::instance()
{
    static Database db;
    return db;
}

int Database::schemaVersion() { return 1; }

Error Database::open(const QString &legacyDbPath)
{
    m_path = legacyDbPath;
    const QFileInfo fi(legacyDbPath);
    const QString dataDir = fi.absolutePath();
    if (!QDir().mkpath(dataDir)) {
        m_lastError = QStringLiteral("无法创建数据目录：%1").arg(dataDir);
        return Error::io(m_lastError);
    }
    const Error e = MetadataStore::instance().initialize(dataDir, legacyDbPath);
    m_lastError = e ? e.message() : QString();
    m_opened = MetadataStore::instance().isReady();
    return e;
}

bool Database::isOpen() const { return m_opened || MetadataStore::instance().isReady(); }
QString Database::lastError() const { return m_lastError; }
QString Database::path() const { return m_path; }
int Database::userVersion() const { return schemaVersion(); }

} // namespace pixora
