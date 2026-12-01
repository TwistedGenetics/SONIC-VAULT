// macOS system integration: preferences the interface follows (D-24: scroll bars respect the macOS
// setting) and App Nap state for the responsiveness measurements (SV-R26).
#include "MacSystem.h"
#include "StallMonitor.h"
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

void installSystemEventObservers()
{
    static bool installed = false;
    if (installed) return;
    installed = true;
    auto event = [] (const char* name) { StallMonitor::get().noteEvent (name, StallMonitor::nowMs()); };
    auto state = [] (const char* name, bool on) { StallMonitor::get().noteState (name, on, StallMonitor::nowMs()); };
    NSNotificationCenter* app = [NSNotificationCenter defaultCenter];
    NSNotificationCenter* ws = [[NSWorkspace sharedWorkspace] notificationCenter];
    NSOperationQueue* main = [NSOperationQueue mainQueue];
    struct E { NSNotificationCenter* centre; NSNotificationName name; const char* label; int kind; };   // kind: 0 event, 1 state on, 2 state off
    const E list[] = {
        { app, NSApplicationDidBecomeActiveNotification, "app became active", 0 },
        { app, NSApplicationDidResignActiveNotification, "app resigned active", 0 },
        { app, NSApplicationDidChangeScreenParametersNotification, "display configuration changed", 0 },
        { app, NSWindowDidChangeOcclusionStateNotification, "window visibility changed", 0 },
        { app, NSMenuDidBeginTrackingNotification, "menu tracking", 1 },
        { app, NSMenuDidEndTrackingNotification, "menu tracking", 2 },
        { app, NSWindowWillStartLiveResizeNotification, "window live resize", 1 },
        { app, NSWindowDidEndLiveResizeNotification, "window live resize", 2 },
        { app, NSProcessInfoThermalStateDidChangeNotification, "thermal state changed", 0 },
        { ws, NSWorkspaceWillSleepNotification, "system will sleep", 0 },
        { ws, NSWorkspaceDidWakeNotification, "system woke", 0 },
        { ws, NSWorkspaceScreensDidSleepNotification, "displays slept", 0 },
        { ws, NSWorkspaceScreensDidWakeNotification, "displays woke", 0 },
        { ws, NSWorkspaceSessionDidResignActiveNotification, "user session inactive", 0 },
        { ws, NSWorkspaceSessionDidBecomeActiveNotification, "user session active", 0 },
    };
    for (const auto& e : list)
    {
        const char* label = e.label;
        const int kind = e.kind;
        [e.centre addObserverForName: e.name object: nil queue: main usingBlock: ^(NSNotification*) {
            if (kind == 0) event (label); else state (label, kind == 1);
        }];
    }
}
} // namespace sv::gui
