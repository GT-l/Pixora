// Windows 实现：对 Pixora 主窗口启用 DWM 深色标题栏（沉浸模式）。
#include "SystemAppearance.h"

#include <QtGlobal>   // Q_OS_WIN 必须先经 Qt 头定义，否则整段实现会被跳过

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#include <shobjidl_core.h>
#include <QWindow>

namespace pixora {

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

void applyDarkAppearance(QWindow *window)
{
    // 任务栏使用应用程序显式 AppUserModelID 分组并显示 exe 内嵌图标，
    // 不设置时 Windows 会用默认程序图标（空白页）。
    SetCurrentProcessExplicitAppUserModelID(L"Pixora.PhotoManager");
    if (!window) return;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) return;
    BOOL dark = TRUE;
    // 20 为 Win10 20H1+ / Win11 的标准属性；旧版 1809-1909 用 19
    if (FAILED(DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE,
                                     &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
}

} // namespace pixora
#endif
