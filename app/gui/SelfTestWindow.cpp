#include "SelfTestWindow.h"
#include <cmath>
#include <vector>
#if JUCE_MAC
 #include <ApplicationServices/ApplicationServices.h>
 #include <unistd.h>
#endif

namespace sv::gui::selftest {
namespace {
std::string line (const std::string& s) { return "      " + s + "\n"; }
std::string rect (juce::Rectangle<float> r) { return std::to_string ((int) r.getX()) + "," + std::to_string ((int) r.getY()) + " " + std::to_string ((int) r.getWidth()) + " x " + std::to_string ((int) r.getHeight()); }

#if JUCE_MAC
std::string textOf (CFDictionaryRef d, CFStringRef key)
{
    const auto s = static_cast<CFStringRef> (CFDictionaryGetValue (d, key));
    char t[256] = {};
    if (s == nullptr || CFGetTypeID (s) != CFStringGetTypeID() || ! CFStringGetCString (s, t, sizeof t, kCFStringEncodingUTF8)) return "(no name)";
    return t;
}
double numberOf (CFDictionaryRef d, CFStringRef key)
{
    const auto n = static_cast<CFNumberRef> (CFDictionaryGetValue (d, key));
    double v = 0;
    if (n == nullptr || CFGetTypeID (n) != CFNumberGetTypeID() || ! CFNumberGetValue (n, kCFNumberDoubleType, &v)) return -1;
    return v;
}
#endif
} // namespace

bool sameWindow (juce::Rectangle<float> s, juce::Rectangle<float> box, float usableBottom)
{
    if (std::abs (s.getX() - box.getX()) >= 3 || std::abs (s.getWidth() - box.getWidth()) >= 3) return false;
    if (std::abs (s.getBottom() - box.getBottom()) < 3) return true;
    // One that reaches beyond the display: the system makes it lower, JUCE goes on with the height it asked for (run 284). Its top is right:
    // the content begins below a title bar of 28 to 32 points.
    const float bar = s.getY() - box.getY();
    return s.getBottom() > usableBottom && box.getBottom() < s.getBottom() && bar > -3 && bar < 40;
}

WindowsThere windowsAt (juce::Point<float> p, const juce::Component* wanted)
{
    WindowsThere r;
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor();
    r.text = line ("windows at " + std::to_string ((int) p.x) + ", " + std::to_string ((int) p.y) + ", from front to back:");
    std::vector<juce::Rectangle<float>> seen;                                       // ours that a person can see, in points of the display
    auto& d = juce::Desktop::getInstance();
    for (int i = d.getNumComponents(); --i >= 0;)
    {
        auto* c = d.getComponent (i);
        const auto b = c->getScreenBounds().toFloat();
        if (c->isVisible() && c->getAlpha() > 0.05f) seen.push_back (b * k);
        if (! b.contains (p)) continue;
        r.text += line ("ours: \"" + c->getName().toStdString() + "\" " + rect (b) + (c->isVisible() ? ", visible" : ", NOT visible") + (c->isOpaque() ? ", opaque" : ", not opaque") + ", alpha " + std::to_string (c->getAlpha())
                        + (c == wanted ? "  <- the one wanted" : ""));
    }
   #if JUCE_MAC
    const auto at = CGPointMake (p.x * k, p.y * k);
    if (const auto all = CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenOnly, kCGNullWindowID))
    {
        for (CFIndex i = 0; i < CFArrayGetCount (all); ++i)
        {
            const auto w = static_cast<CFDictionaryRef> (CFArrayGetValueAtIndex (all, i));
            const auto bounds = static_cast<CFDictionaryRef> (CFDictionaryGetValue (w, kCGWindowBounds));
            CGRect b;
            if (bounds == nullptr || ! CGRectMakeWithDictionaryRepresentation (bounds, &b) || ! CGRectContainsPoint (b, at)) continue;
            const juce::Rectangle<float> box ((float) b.origin.x, (float) b.origin.y, (float) b.size.width, (float) b.size.height);
            const bool mine = (int) numberOf (w, kCGWindowOwnerPID) == (int) getpid();
            const double alpha = numberOf (w, kCGWindowAlpha);
            r.text += line ("system: " + textOf (w, kCGWindowOwnerName) + (mine ? " (this app)" : "") + ", window \"" + textOf (w, kCGWindowName) + "\" no. " + std::to_string ((int) numberOf (w, kCGWindowNumber))
                            + ", layer " + std::to_string ((int) numberOf (w, kCGWindowLayer)) + ", " + rect (box) + ", alpha " + std::to_string (alpha));
            if (! mine) continue;
            // JUCE knows the content; the system's window has a title bar above it
            bool known = alpha > 0.05;
            if (known)
            {
                known = false;
                for (const auto& s : seen) known = known || sameWindow (s, box, (float) usableDisplay().getBottom() * k);
            }
            if (! known && r.leftover.empty()) r.leftover = "a window of this app that nobody can see lies at " + rect (box) + ", layer " + std::to_string ((int) numberOf (w, kCGWindowLayer)) + ", alpha " + std::to_string (alpha);
        }
        CFRelease (all);
    }
   #endif
    return r;
}

bool systemShows (juce::Rectangle<float> bounds)
{
    bool there = false;
   #if JUCE_MAC
    const auto wanted = bounds * juce::Desktop::getInstance().getGlobalScaleFactor();
    if (const auto all = CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenOnly, kCGNullWindowID))
    {
        for (CFIndex i = 0; i < CFArrayGetCount (all); ++i)
        {
            const auto w = static_cast<CFDictionaryRef> (CFArrayGetValueAtIndex (all, i));
            const auto box = static_cast<CFDictionaryRef> (CFDictionaryGetValue (w, kCGWindowBounds));
            CGRect b;
            if ((int) numberOf (w, kCGWindowOwnerPID) != (int) getpid() || box == nullptr || ! CGRectMakeWithDictionaryRepresentation (box, &b)) continue;
            there = there || (std::abs ((float) b.size.width - wanted.getWidth()) < 3 && std::abs ((float) b.size.height - wanted.getHeight()) < 3);
        }
        CFRelease (all);
    }
   #else
    juce::ignoreUnused (bounds);
   #endif
    return there;
}

} // namespace sv::gui::selftest
