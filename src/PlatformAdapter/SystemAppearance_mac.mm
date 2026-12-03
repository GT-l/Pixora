// macOS 实现：强制 Dark Aqua 外观，让系统标题栏与 Pixora 深色界面融为一体。
#import "SystemAppearance.h"

#import <AppKit/NSApplication.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/AppKit.h>

#import <QWindow>

namespace pixora {

void applyDarkAppearance(QWindow *)
{
    if (NSApplication *app = [NSApplication sharedApplication]) {
        NSAppearanceName darkName = NSAppearanceNameDarkAqua;
        NSAppearance *dark = [NSAppearance appearanceNamed:darkName];
        if (dark) {
            // 仅影响系统标题栏/菜单栏外观，不改变应用自身 QML 颜色
            [app setAppearance:dark];
        }
    }
}

} // namespace pixora
