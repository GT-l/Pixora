#include "PlatformAdapter.h"
#include "MacPlatformAdapter.h"
#include "WindowsPlatformAdapter.h"

namespace pixora {

PlatformAdapter &PlatformAdapter::instance()
{
#ifdef Q_OS_MACOS
    static MacPlatformAdapter adapter;
#else
    static WindowsPlatformAdapter adapter;
#endif
    return adapter;
}

} // namespace pixora
