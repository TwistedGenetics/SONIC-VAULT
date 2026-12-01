// macOS system preferences the interface follows (D-24: scroll bars respect the macOS setting).
#include "MacSystem.h"
#import <AppKit/AppKit.h>

namespace sv::gui {
bool systemPrefersOverlayScrollbars()
{
    // "Show scroll bars: automatically / when scrolling / always" in System Settings > Appearance.
    return [NSScroller preferredScrollerStyle] == NSScrollerStyleOverlay;
}
} // namespace sv::gui
