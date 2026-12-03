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
    virtual Error installUpdate(const QString &packagePath) const = 0;
    virtual void revealInFileManager(const QString &path) const = 0;
    virtual QString folderPickerTitle() const = 0;
    virtual QString keyModifierName() const = 0;   // Cmd / Ctrl

    virtual ~PlatformAdapter() = default;

protected:
    explicit PlatformAdapter(QObject *parent = nullptr) : QObject(parent) {}
    Q_DISABLE_COPY(PlatformAdapter)
};

} // namespace pixora
