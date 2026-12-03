#pragma once

class QWindow;

namespace pixora {

// 系统标题栏外观适配：让系统栏与应用界面同色，避免「软件一个色、系统栏一个色」。
// macOS：把 NSApp 外观设为 Dark Aqua（标题栏/菜单栏随主题变深）。
// Windows：对指定窗口启用 DWM 深色标题栏（Win10 1809+/Win11）。
void applyDarkAppearance(QWindow *window);

} // namespace pixora
