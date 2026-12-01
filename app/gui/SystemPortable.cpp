// Non-macOS builds (the Linux screenshot build): no system scroll-bar preference.
#include "MacSystem.h"
namespace sv::gui {
bool systemPrefersOverlayScrollbars() { return false; }
}
