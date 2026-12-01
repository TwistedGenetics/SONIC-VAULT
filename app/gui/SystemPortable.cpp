// Systems other than macOS: no overlay scroll bar preference, no App Nap.
#include "MacSystem.h"
#include <juce_gui_basics/juce_gui_basics.h>
namespace sv::gui {
bool systemPrefersOverlayScrollbars() { return false; }
bool appInFrontAndVisible() { return juce::Process::isForegroundProcess(); }
void beginUserInitiatedActivity (const char*) {}
void endUserInitiatedActivity() {}
void installSystemEventObservers() {}
}
