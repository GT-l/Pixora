#include "OperationRepository.h"
#include "MetadataStore.h"

namespace pixora {

Error OperationRepository::log(const QString &kind, const QString &source, const QString &target,
                               bool success, const QString &error) const
{
    return MetadataStore::instance().logOperation(kind, source, target, success, error);
}

QVector<QJsonObject> OperationRepository::recent(int limit) const
{
    return MetadataStore::instance().recentOperations(limit);
}

int OperationRepository::count() const
{
    return MetadataStore::instance().operationCount();
}

} // namespace pixora
