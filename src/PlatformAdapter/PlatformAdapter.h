#pragma once

#include "Error.h"

#include <QObject>
#include <QString>
#include <QStringList>

namespace pixora {

// 平台差异集中在此接口：业务模块不得直接依赖某个平台实现。
class PlatformAdapter : public QObject
{
    Q_OBJECT
public:
    static PlatformAdapter &instance();

    virtual QString platformName() const = 0;
    virtual QString appDataDir() const = 0;
    virtual QString cacheDir() const = 0;
    virtual QString databasePath() const = 0;
    virtual QString thumbnailDir() const = 0;

    virtual Error moveToTrash(const QString &path) const = 0;

    // ---- 热更新协议 ----
    // prepareHotUpdate：解压更新包到 staging 目录、校验内容、生成「等待进程退出 →
    // 替换 → 重启」的更新脚本。成功后即可调用 restartToUpdate。
    virtual Error prepareHotUpdate(const QString &packagePath) const = 0;
    // restartToUpdate：以 detached 方式启动更新脚本；调用方随后应退出应用，
    // 脚本会在进程退出后完成替换并重新启动应用。
    virtual Error restartToUpdate() const = 0;
    // 热更新是否可用（如开发目录运行、无安装目录写权限时可能不可用）
    virtual bool hotUpdateSupported() const = 0;

    virtual void revealInFileManager(const QString &path) const = 0;
    virtual QString folderPickerTitle() const = 0;
    virtual QString keyModifierName() const = 0;   // Cmd / Ctrl

    virtual ~PlatformAdapter() = default;

protected:
    explicit PlatformAdapter(QObject *parent = nullptr) : QObject(parent) {}
    Q_DISABLE_COPY(PlatformAdapter)
};

} // namespace pixora
