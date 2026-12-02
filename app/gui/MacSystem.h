#pragma once
namespace sv::gui {
/** True when macOS shows overlay scroll bars (System Settings > Appearance > Show scroll bars). Always
    false on other systems. */
bool systemPrefersOverlayScrollbars();

/** SV-R26: whether the app is the active application and at least one of its windows is visible
    (not hidden, minimised or fully covered). macOS throttles the timers of an app that is not
    visible (App Nap), which lengthens timer intervals without any work on the message thread; the
    responsiveness report records this state for every long interval. Other systems: whether the
    process is in the foreground. */
bool appInFrontAndVisible();

/** SV-R26: while held, macOS treats the app's work as user-initiated and does not nap it (timers
    are not throttled and scanning keeps its speed in the background). Nested calls are counted.
    No effect on other systems. Message thread. */
void beginUserInitiatedActivity (const char* reason);
void endUserInitiatedActivity();

/** SV-R35: records system events on the message thread for the responsiveness report: application
    activation, system sleep and wake, display sleep and changes, thermal state, and the states menu
    tracking and window live resize. Idempotent. Other systems: nothing. */
void installSystemEventObservers();
}
