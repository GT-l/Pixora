#pragma once

#include "PlatformAdapter.h"

namespace pixora {

class WindowsPlatformAdapter final : public PlatformAdapter
{
public:
    QString platformName() const override;
    QString appDataDir() const override;
    QString cacheDir() const override;
    QString databasePath() const override;
    QString thumbnailDir() const override;
    Error moveToTrash(const QString &path) const override;
    Error prepareHotUpdate(const QString &packagePath) const override;
    Error restartToUpdate() const override;
    bool hotUpdateSupported() const override;
    void revealInFileManager(const QString &path) const override;
    QString folderPickerTitle() const override;
    QString keyModifierName() const override;

    // 可测试的热更新核心：PowerShell 解压 zip 到 stagingRoot/staging、定位 Pixora.exe、
    // 生成「等进程退出 → 覆盖 appDirPath → 重启」脚本。静态方法便于单元测试。
    static Error buildUpdateScript(const QString &stagingRoot, const QString &packagePath,
                                   const QString &appDirPath, QString *stagedRootOut);
};

} // namespace pixora
