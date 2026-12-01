// macOS system integration: preferences the interface follows (D-24: scroll bars respect the macOS
// setting) and App Nap state for the responsiveness measurements (SV-R26).
#include "MacSystem.h"
#import <AppKit/AppKit.h>

namespace sv::gui {
bool systemPrefersOverlayScrollbars()
{
    // "Show scroll bars: automatically / when scrolling / always" in System Settings > Appearance.
    return [NSScroller preferredScrollerStyle] == NSScrollerStyleOverlay;
}

bool appInFrontAndVisible()
{
    if (! [NSApp isActive]) return false;
    for (NSWindow* w in [NSApp windows])
        if ([w isVisible] && ! [w isMiniaturized] && ([w occlusionState] & NSWindowOcclusionStateVisible) != 0) return true;
    return false;
}

namespace { id<NSObject> activity = nil; int activityDepth = 0; }

void beginUserInitiatedActivity (const char* reason)
{
    if (activityDepth++ > 0) return;
    activity = [[NSProcessInfo processInfo] beginActivityWithOptions: NSActivityUserInitiatedAllowingIdleSystemSleep
                                                              reason: [NSString stringWithUTF8String: reason]];
#if ! __has_feature(objc_arc)
    [activity retain];
#endif
}

void endUserInitiatedActivity()
{
    if (activityDepth == 0 || --activityDepth > 0) return;
    if (activity != nil)
    {
        [[NSProcessInfo processInfo] endActivity: activity];
#if ! __has_feature(objc_arc)
        [activity release];
#endif
        activity = nil;
    }
}
} // namespace sv::gui
