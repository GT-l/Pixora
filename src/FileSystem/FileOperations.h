#pragma once

#include "Error.h"
#include "PixoraTypes.h"

#include <QObject>

namespace pixora {

// 文件操作：复制/移动/重命名/删除到废纸篓。
// 默认复制、不静默覆盖；耗时操作异步执行。
class FileOperations : public QObject
{
    Q_OBJECT
public:
    explicit FileOperations(QObject *parent = nullptr);

    FileOpResult copy(const QString &source, const QString &target,
                      ConflictPolicy policy = ConflictPolicy::AutoRename) const;
    FileOpResult move(const QString &source, const QString &target,
                      ConflictPolicy policy = ConflictPolicy::AutoRename) const;
    FileOpResult rename(const QString &source, const QString &newName) const;
    FileOpResult trash(const QString &path) const;   // 平台适配器决定废纸篓实现

    // 冲突时生成 "name (1).ext" 形式的唯一路径
    static QString uniquePath(const QString &target);

    // 预演：返回每个目标路径是否会冲突
    static QStringList conflicts(const QStringList &sources, const QString &targetDir);
};

} // namespace pixora
