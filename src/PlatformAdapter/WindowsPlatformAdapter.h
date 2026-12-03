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
    Error installUpdate(const QString &packagePath) const override;
    void revealInFileManager(const QString &path) const override;
    QString folderPickerTitle() const override;
    QString keyModifierName() const override;
};

} // namespace pixora
