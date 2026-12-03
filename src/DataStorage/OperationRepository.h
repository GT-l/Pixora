#pragma once

#include "Error.h"
#include "PixoraTypes.h"

namespace pixora {

// 文件操作记录：用于操作历史与失败任务恢复。
class OperationRepository
{
public:
    Error log(const QString &kind, const QString &source, const QString &target,
              bool success, const QString &error = QString()) const;
    QVector<QJsonObject> recent(int limit = 50) const;
    int count() const;
};

} // namespace pixora
