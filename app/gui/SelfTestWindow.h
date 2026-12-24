#pragma once
// What the app's self-tests need of the system they run on, and nothing of the app: the keyboard, the display's room, and whether the
// mouse reaches a place. Written after run 281 on GitHub's Mac (display 1024 x 768, 1024 x 677 of it free), where
//  - a process started from a shell is not the active app, so nothing typed arrives until it is made so;
//  - a window with a title bar is never taller than the display below the menu bar (content 716 there; its width is left alone);
//  - JUCE asks the system which window lies under the pointer, so a press beyond the display reaches nothing.
// SV_SELFTEST_DISPLAY="1024x768,23,68" (width x height, menu bar, Dock) makes any system behave like that; only self-tests read it.
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#if JUCE_MAC
 #include <dlfcn.h>
#endif

namespace sv::gui::selftest {

struct Pretended { int w = 0, h = 0, menuBar = 0, dock = 0; };
inline const std::optional<Pretended>& pretended()
{
    static const auto p = []() -> std::optional<Pretended>
    {
        Pretended d;
        const char* s = std::getenv ("SV_SELFTEST_DISPLAY");
        if (s == nullptr || *s == 0) return {};
        if (std::sscanf (s, "%dx%d,%d,%d", &d.w, &d.h, &d.menuBar, &d.dock) == 4 && d.w > 0 && d.h > d.menuBar + d.dock) return d;
        std::fprintf (stderr, "SV_SELFTEST_DISPLAY is not WIDTHxHEIGHT,MENUBAR,DOCK: %s\n", s);
        std::exit (2);
    }();
    return p;
}
constexpr int titleBar = 29;                                        // of a window of the system, as measured on that Mac: 768 - 23 - 29 = 716

/** The display, and the part of it that windows can use, in the app's units. */
inline juce::Rectangle<int> wholeDisplay()
{
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor();
    if (const auto& p = pretended()) return (juce::Rectangle<float> (0, 0, (float) p->w, (float) p->h) / k).toNearestInt();
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d != nullptr ? d->totalArea : juce::Rectangle<int> (0, 0, 1920, 1200);
}
inline juce::Rectangle<int> usableDisplay()
{
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor();
    if (const auto& p = pretended()) return (juce::Rectangle<float> (0, (float) p->menuBar, (float) p->w, (float) (p->h - p->menuBar - p->dock)) / k).toNearestInt();
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d != nullptr ? d->userBounds.toNearestInt() : juce::Rectangle<int> (0, 0, 1920, 1200);
}
inline bool titled (const juce::Component& c) { const auto* w = dynamic_cast<const juce::TopLevelWindow*> (&c); return w != nullptr && w->isUsingNativeTitleBar(); }

/** With the variable: every window with a title bar is held as macOS holds it, also those the app opens itself. Kept by a self-test. */
class HeldWindows final : private juce::Timer
{
public:
    HeldWindows() { if (pretended()) startTimer (2); }
    static void hold (juce::Component& c)
    {
        if (! pretended() || ! c.isOnDesktop() || ! titled (c)) return;
        const float k = c.getDesktopScaleFactor();
        const int tallest = (int) ((float) (pretended()->h - pretended()->menuBar - titleBar) / k), top = (int) std::ceil ((float) (pretended()->menuBar + titleBar) / k);
        const auto b = c.getBounds();
        const auto held = b.withY (std::max (b.getY(), top)).withHeight (std::min (b.getHeight(), tallest));
        if (held != b) c.setBounds (held);
    }
private:
    void timerCallback() override
    {
        auto& d = juce::Desktop::getInstance();
        for (int i = d.getNumComponents(); --i >= 0;) if (i < d.getNumComponents()) hold (*d.getComponent (i));
    }
};

/** Lets the system carry out a window's move, on macOS, where it may wait for the end of the message being handled. */
inline void letSystemMove()
{
   #if JUCE_MAC
    using Run = int (*) (const void*, double, unsigned char);
    static const auto run = reinterpret_cast<Run> (dlsym (RTLD_DEFAULT, "CFRunLoopRunInMode"));
    static const auto* mode = static_cast<const void* const*> (dlsym (RTLD_DEFAULT, "kCFRunLoopDefaultMode"));
    if (run != nullptr && mode != nullptr) (void) run (*mode, 0.01, 0);
   #endif
}

/** Brings a place of a window under the mouse, as a person does who moves the window first when the place lies beyond the display. False
    if it stays out of reach: beyond the display, or covered. While a button is held, a place outside the window itself is left alone. */
inline bool reach (juce::Component& top, juce::Point<float> at, bool held)
{
    const auto inside = top.getLocalBounds().toFloat().contains (at);
    const auto free = usableDisplay().toFloat().reduced (2);
    auto seen = [&] { return free.contains (top.localPointToGlobal (at)); };
    if (! seen() && inside)
    {
        const auto p = top.localPointToGlobal (at);
        const auto to = free.reduced (24).getConstrainedPoint (p);
        auto place = (top.getPosition().toFloat() + (to - p)).roundToInt();
        if (titled (top)) place.y = std::max (place.y, std::min (top.getY(), usableDisplay().getY() + titleBar + 1));   // its title bar stays below the menu bar
        top.setTopLeftPosition (place);
        HeldWindows::hold (top);
        for (int i = 0; i < 50 && ! top.contains (at.roundToInt()); ++i) letSystemMove();
    }
    if (held) return true;
    return top.contains (at.roundToInt()) && (! pretended() || seen());
}

/** The hand on the mouse: before a button goes down the place is brought under it. With the variable, a press that reaches nothing is
    not sent, as on that Mac; elsewhere the system decides, and what is out of reach is said. */
class Hand
{
public:
    bool goes (juce::Component& top, juce::Point<float> at, bool buttons)
    {
        if (buttons && down) { if (! lost) (void) reach (top, at, true); return ! lost; }
        const bool was = std::exchange (down, buttons), wasLost = std::exchange (lost, false);
        if (was && ! buttons) return ! wasLost;                      // let go, where it is
        if (reach (top, at, false)) return true;
        const auto p = top.localPointToGlobal (at);
        if (buttons) { std::printf ("the mouse does not reach %d, %d of the display (%s)\n", (int) p.x, (int) p.y, top.getName().toRawUTF8()); std::fflush (stdout); }
        lost = buttons && pretended();
        return ! pretended();
    }
private:
    bool down = false, lost = false;
};

/** A place on a component that the mouse reaches: its middle, or the nearest one that is in view. */
inline std::optional<juce::Point<float>> placeOn (juce::Component& c)
{
    auto* top = c.getTopLevelComponent();
    const auto b = c.getLocalBounds().toFloat();
    if (reach (*top, top->getLocalPoint (&c, b.getCentre()), false)) return b.getCentre();
    std::optional<juce::Point<float>> best;
    for (int i = 1; i < 20; ++i)
        for (int j = 1; j < 20; ++j)
        {
            const juce::Point<float> p (b.getX() + b.getWidth() * (float) i / 20, b.getY() + b.getHeight() * (float) j / 20);
            const auto at = top->getLocalPoint (&c, p);
            if (! top->contains (at.roundToInt()) || ! usableDisplay().toFloat().reduced (3).contains (top->localPointToGlobal (at)) || top->getComponentAt (at) != &c) continue;
            if (! best || p.getDistanceFrom (b.getCentre()) < best->getDistanceFrom (b.getCentre())) best = p;
        }
    return best;
}

/** The keyboard for a window of ours: what a click on it does (JUCE's own click makes the app the active one and the window the key
    window). The system does it when it likes, so it is asked for again and waited for, up to 10 s. For the message thread, in ticks. */
class Keyboard
{
public:
    enum class State { waiting, here, refused };
    State ask (juce::Component* window)
    {
        auto* peer = window != nullptr ? window->getPeer() : nullptr;
        const auto now = juce::Time::getMillisecondCounter();
        if (! began) { began = now; asked = 0; if (peer != nullptr && peer->isFocused()) { *this = {}; return State::here; } found = describe (peer); }
        if (peer != nullptr && peer->isFocused())
        {
            std::printf ("the keyboard: %s; %s after %u ms\n", found.c_str(), describe (peer).c_str(), (unsigned) (now - *began));
            std::fflush (stdout);
            *this = {};
            return State::here;
        }
        if (now - *began > 10000) { found = describe (peer); began.reset(); return State::refused; }
        if (window != nullptr && (asked == 0 || now - asked > 1000))
        {
            asked = now;
            if (! juce::Process::isForegroundProcess()) juce::Process::makeForegroundProcess();
            window->toFront (true);
        }
        return State::waiting;
    }
    std::string refusal() const { return "the window cannot have the keyboard, so nothing typed would arrive: after 10 s " + found + ". The self-test ends here"; }
private:
    static std::string describe (juce::ComponentPeer* p)
    { return std::string ("app ") + (juce::Process::isForegroundProcess() ? "active" : "not active") + ", window " + (p == nullptr ? "not there" : p->isFocused() ? "focused" : "not focused"); }
    std::optional<juce::uint32> began;
    juce::uint32 asked = 0;
    std::string found;
};

/** Thrown on a self-test's own thread when there is no keyboard: the test says it once, fails, and ends. */
struct NoKeyboard { std::string why; };

/** For a self-test with a thread of its own; `on` runs a function on the message thread and waits for it. */
inline void needKeyboard (const std::function<void (std::function<void()>)>& on, const std::function<juce::Component*()>& window, const std::atomic<bool>& stopping)
{
    Keyboard k;
    while (! stopping)
    {
        auto s = std::make_shared<Keyboard::State> (Keyboard::State::waiting);
        on ([&k, &window, s] { *s = k.ask (window()); });
        if (*s == Keyboard::State::here) return;
        if (*s == Keyboard::State::refused) throw NoKeyboard { k.refusal() };
        juce::Thread::sleep (20);
    }
}

} // namespace sv::gui::selftest
