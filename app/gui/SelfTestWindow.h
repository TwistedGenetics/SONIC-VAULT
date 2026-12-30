#pragma once
// What the app's self-tests need of the system they run on, and nothing of the app: the keyboard, the display's room, and whether the
// mouse reaches a place. Written after run 281 on GitHub's Mac (display 1024 x 768, 1024 x 677 of it free), where
//  - a process started from a shell is not the active app, so nothing typed arrives until it is made so;
//  - a window with a title bar that can be resized is never taller than the display below the menu bar (content 716 there; its width is
//    left alone); one of a fixed size keeps it, and its lower part is out of reach (run 283);
//  - a window is shown, raised and taken away by the system a little after the call: what follows waits for it;
//  - JUCE asks the system which window lies under the pointer, so a press beyond the display, or under another window, reaches nothing.
// SV_SELFTEST_DISPLAY="1024x768,23,68" (width x height, menu bar, Dock) makes any system behave like that; only self-tests read it.
#include <algorithm>
#include <deque>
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
#include <vector>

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

/** Run 286: macOS carries "bring to the front" out a little after the call, and until then its window server names the old window under the mouse; JUCE asks it.
    SV_SELFTEST_LAG=<ms> makes any system answer that late; only self-tests read it. Kept by a self-test, message thread only. */
class LateOrder final : private juce::Timer
{
public:
    static int lag() { static const int ms = [] { const char* t = std::getenv ("SV_SELFTEST_LAG"); return t != nullptr ? std::atoi (t) : 0; }(); return ms; }
    static LateOrder*& current() { static LateOrder* c = nullptr; return c; }
    LateOrder() { current() = this; note(); if (lag() > 0) startTimer (2); }
    ~LateOrder() override { if (current() == this) current() = nullptr; }
    void note()
    {
        const auto now = inFrontFirst();
        if (! seen.empty() && std::equal (now.begin(), now.end(), seen.back().windows.begin(), seen.back().windows.end(), [] (auto* a, auto& b) { return b == a; })) return;
        Seen n { juce::Time::getMillisecondCounter(), {} };
        for (auto* c : now) n.windows.emplace_back (c);
        seen.push_back (std::move (n));
        while (seen.size() > 1 && seen[1].at + (juce::uint32) lag() <= juce::Time::getMillisecondCounter()) seen.pop_front();
    }
    /** Whether another window lies in front than when this was asked last. */
    static bool orderChanged()
    {
        auto* o = current();
        if (o == nullptr) return false;
        const auto now = inFrontFirst();
        if (std::equal (now.begin(), now.end(), o->known.begin(), o->known.end(), [] (auto* a, auto& b) { return b == a; })) return false;
        o->known.clear();
        for (auto* c : now) o->known.emplace_back (c);
        return true;
    }
    /** What the late system says: `top` is the first of our windows at this place. */
    bool first (const juce::Component& top, juce::Point<float> onDisplay)
    {
        note();
        const auto now = juce::Time::getMillisecondCounter();
        const Seen* then = &seen.front();
        for (auto& x : seen) if (x.at + (juce::uint32) lag() <= now) then = &x;
        for (auto& w : then->windows)
            if (w != nullptr && w->isVisible() && w->getScreenBounds().toFloat().withTop ((float) w->getScreenY() - (float) (titled (*w) ? titleBar : 0)).contains (onDisplay)) return w == &top;
        return true;
    }
private:
    /** Every window of ours that takes the mouse, from front to back. */
    static std::vector<juce::Component*> inFrontFirst()
    {
        auto& d = juce::Desktop::getInstance();
        std::vector<juce::Component*> now;
        for (int i = d.getNumComponents(); --i >= 0;) if (auto* c = d.getComponent (i); c->isVisible() && c->getPeer() != nullptr && (c->getPeer()->getStyleFlags() & juce::ComponentPeer::windowIgnoresMouseClicks) == 0) now.push_back (c);
        return now;
    }
    std::vector<juce::Component::SafePointer<juce::Component>> known;
    struct Seen { juce::uint32 at; std::vector<juce::Component::SafePointer<juce::Component>> windows; };
    void timerCallback() override { note(); }
    std::deque<Seen> seen;
};

/** With the variable: every window with a title bar is held as macOS holds it, also those the app opens itself. Kept by a self-test. */
class HeldWindows final : private juce::Timer
{
public:
    HeldWindows() { if (pretended()) startTimer (2); }
    LateOrder late;
    static void hold (juce::Component& c)
    {
        if (! pretended() || ! c.isOnDesktop() || ! titled (c)) return;
        const float k = c.getDesktopScaleFactor();
        const int tallest = (int) ((float) (pretended()->h - pretended()->menuBar - titleBar) / k), top = (int) std::ceil ((float) (pretended()->menuBar + titleBar) / k);
        const auto b = c.getBounds();
        const auto* w = dynamic_cast<const juce::ResizableWindow*> (&c);
        const auto held = b.withY (std::max (b.getY(), top)).withHeight (w != nullptr && w->isResizable() ? std::min (b.getHeight(), tallest) : b.getHeight());
        if (held != b) c.setBounds (held);
    }
private:
    void timerCallback() override
    {
        auto& d = juce::Desktop::getInstance();
        for (int i = d.getNumComponents(); --i >= 0;) if (i < d.getNumComponents()) hold (*d.getComponent (i));
    }
};

/** Whether the mouse reaches a place of a window now: on the display, and nothing over it. */
inline bool reached (juce::Component& top, juce::Point<float> at)
{
    const bool late = LateOrder::lag() > 0 && LateOrder::current() != nullptr;           // then only the late order counts, as on macOS
    const bool open = late ? top.getLocalBounds().contains (at.roundToInt()) && LateOrder::current()->first (top, top.localPointToGlobal (at)) : top.contains (at.roundToInt());
    return open && (! pretended() || usableDisplay().toFloat().reduced (2).contains (top.localPointToGlobal (at)));
}

/** Every window at a place of the display, from front to back: ours as JUCE knows them, and on macOS all windows of the system with their
    owners. `leftover` names a window of this app that is there and that no person can see: it would take their clicks. */
struct WindowsThere { std::string text, leftover; };
/** Whether a window of the system (its title bar included) is the one JUCE knows by its content; usableBottom: where the part of the display
    that windows can use ends. All in points of the display. */
bool sameWindow (juce::Rectangle<float> content, juce::Rectangle<float> ofSystem, float usableBottom);
WindowsThere windowsAt (juce::Point<float> onDisplay, const juce::Component* wanted);
/** Whether macOS itself has a window of this app on the display with these bounds, in the app's units. Never true on other systems. */
bool systemShows (juce::Rectangle<float> bounds);

/** A place on a component that the mouse reaches: its middle, or the nearest one that is in view. Moves nothing. */
inline std::optional<juce::Point<float>> placeOn (juce::Component& c)
{
    auto* top = c.getTopLevelComponent();
    const auto b = c.getLocalBounds().toFloat();
    if (reached (*top, top->getLocalPoint (&c, b.getCentre()))) return b.getCentre();
    std::optional<juce::Point<float>> best;
    for (int i = 1; i < 20; ++i)
        for (int j = 1; j < 20; ++j)
        {
            const juce::Point<float> p (b.getX() + b.getWidth() * (float) i / 20, b.getY() + b.getHeight() * (float) j / 20);
            const auto at = top->getLocalPoint (&c, p);
            if (! reached (*top, at) || ! usableDisplay().toFloat().reduced (3).contains (top->localPointToGlobal (at)) || top->getComponentAt (at) != &c) continue;
            if (! best || p.getDistanceFrom (b.getCentre()) < best->getDistanceFrom (b.getCentre())) best = p;
        }
    return best;
}

/** SV-ENG-049: which window lies in front, and why. Every time a window of ours comes to the front this says when, and from where in the code.
    A display without a window manager (Xvfb) keeps for ever the window opened last in front, whatever the app asks for; JUCE takes the next move
    or resize of that window for "came to the front" (XWindowSystem::handleConfigureNotifyEvent) and lays it over the one a person works in. A desktop has a window
    manager that puts the window in front that the app asks for. So the display's own order follows ours here. SV_SELFTEST_ORDER=off leaves it as it was. */
class WindowOrder : private juce::ComponentListener
{
public:
    ~WindowOrder() override { for (auto& w : windows) if (w != nullptr) w->removeComponentListener (this); }
    /** For the message thread, before and after every step: windows opened since are looked after too. */
    void look()
    {
        auto& d = juce::Desktop::getInstance();
        for (int i = d.getNumComponents(); --i >= 0;)
            if (auto* c = d.getComponent (i); titled (*c) && std::none_of (windows.begin(), windows.end(), [c] (auto& w) { return w == c; }))
            {
                c->addComponentListener (this);
                windows.emplace_back (c);
            }
        windows.erase (std::remove_if (windows.begin(), windows.end(), [] (auto& w) { return w == nullptr; }), windows.end());
    }
    /** The last times a window came to the front, newest first. `inStep`: by a step of the test, or while none ran. */
    std::string text() const
    {
        std::string s = "      came to the front, newest first:\n";
        for (auto e = events.rbegin(); e != events.rend(); ++e) s += "      " + *e;
        return s;
    }
    const bool* inStep = nullptr;
private:
    void componentBroughtToFront (juce::Component& c) override
    {
        events.push_back (std::to_string (juce::Time::getMillisecondCounter() % 1000000) + " ms " + (inStep != nullptr && *inStep ? "in a step" : "between steps") + ": \"" + c.getName().toStdString() + "\"\n" + trace());
        while (events.size() > 8) events.pop_front();
       #if JUCE_LINUX
        static const bool off = juce::SystemStats::getEnvironmentVariable ("SV_SELFTEST_ORDER", {}) == "off";
        if (off || c.getPeer() == nullptr) return;
        for (auto& w : windows) if (w != nullptr && w != &c && w->getPeer() != nullptr && w->isVisible()) c.getPeer()->toBehind (w->getPeer());      // on X11: puts the other one right below this one
       #endif
    }
    static std::string trace()
    {
        std::string s;
        const auto lines = juce::StringArray::fromLines (juce::SystemStats::getStackBacktrace());
        for (int i = 0; i < std::min (16, lines.size()); ++i) s += "        " + lines[i].fromLastOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false).toStdString();
        return s + "\n";
    }
    std::vector<juce::Component::SafePointer<juce::Component>> windows;
    std::deque<std::string> events;
};

/** What the mouse is to reach: a place on a component, or any part of it. */
struct Target { juce::Component* c = nullptr; std::optional<juce::Point<float>> at = std::nullopt; };

/** Brings a target under the mouse as a person does, who moves the window when the place lies beyond the display, clicks on the window when
    another lies over it, and pushes it aside from something that stays in front. For the message thread, in ticks: it never waits itself
    and never runs messages, so that no step can start inside another one. Always a step of its own, before the one that presses. */
class Bring
{
public:
    enum class State { waiting, done };
    std::string leftover;                                            // a window of this app that nobody can see lay over it
    bool outOfReach = false;                                         // everything was tried

    State ask (const Target& t)
    {
        if (t.c == nullptr) return State::done;
        auto* top = t.c->getTopLevelComponent();
        const auto at = top->getLocalPoint (t.c, t.at.value_or (t.c->getLocalBounds().toFloat().getCentre()));
        if (t.at ? reached (*top, at) : placeOn (*t.c).has_value()) return State::done;
        const auto now = juce::Time::getMillisecondCounter();
        if (tries > 0 && now - since < 700) return State::waiting;                 // the system carries the last one out when it likes
        since = now;
        switch (tries++)
        {
            case 0: into (*top, at, {}); return State::waiting;
            case 1:
            {
                const auto there = windowsAt (top->localPointToGlobal (at), top);
                std::printf ("%s", there.text.c_str());
                std::fflush (stdout);
                leftover = there.leftover;
                top->toFront (true);
                return State::waiting;
            }
            case 2: into (*top, at, { 300, 0 }); return State::waiting;
            case 3: into (*top, at, { -300, 0 }); return State::waiting;
            case 4: into (*top, at, { 0, 220 }); return State::waiting;
            default: outOfReach = true; return State::done;                       // the press says so
        }
    }
private:
    /** The window is moved so that the place is on the display, `aside` from where it was. */
    static void into (juce::Component& top, juce::Point<float> at, juce::Point<float> aside)
    {
        if (! top.getLocalBounds().toFloat().contains (at)) return;
        const auto p = top.localPointToGlobal (at);
        const auto to = usableDisplay().toFloat().reduced (26).getConstrainedPoint (p + aside);
        auto place = (top.getPosition().toFloat() + (to - p)).roundToInt();
        if (titled (top)) place.y = std::max (place.y, usableDisplay().getY() + titleBar + 1);            // its title bar stays below the menu bar
        top.setTopLeftPosition (place);
        HeldWindows::hold (top);
    }
    int tries = 0;
    juce::uint32 since = 0;
};

/** SV-ENG-049: waits until everything asked of the display about our windows has happened, and the app has taken in what the display said about it.
    X11: a slow app can leave messages about its windows (shown, moved) lying for more than a second while it works off its own, and JUCE takes them for "came to the front" then.
    macOS (run 286): the window server carries the calls out later, and names the old window under the mouse until then.
    Both work in order. So a small window is shown last: when the display itself reports it, all before it is done. */
struct Mark final : juce::Component
{
    Mark() { setOpaque (true); }
    void paint (juce::Graphics& g) override { g.fillAll (findColour (juce::ResizableWindow::backgroundColourId)); }
    void broughtToFront() override { came = came || armed; }
    static constexpr int w = 37, h = 23;                             // no other window has this size
    bool armed = false, came = false;
    juce::uint32 since = 0;
};
inline bool displayShows (const Mark& m)
{
   #if JUCE_MAC
    return systemShows (m.getScreenBounds().toFloat());
   #else
    return m.came && juce::Time::getMillisecondCounter() - m.since >= (juce::uint32) LateOrder::lag();
   #endif
}
inline void systemHasSpoken (const std::function<void (std::function<void()>)>& on, const std::atomic<bool>& stopping)
{
    static const bool off = juce::SystemStats::getEnvironmentVariable ("SV_SELFTEST_MARK", {}) == "off";       // for the proof that it is needed
    if (off) return;
    auto mark = std::make_shared<std::unique_ptr<Mark>>();
    auto shown = std::make_shared<bool> (false);
    for (int tries = 0; tries < 10 && ! *shown && ! stopping; ++tries)           // on X11 its message can be taken in before anyone listens: then another one
    {
        on ([mark]
        {
            *mark = std::make_unique<Mark>();
            (*mark)->setBounds (juce::Rectangle<int> (Mark::w, Mark::h).withPosition (usableDisplay().getTopLeft().translated (4, 4)));
            (*mark)->addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresMouseClicks | juce::ComponentPeer::windowIgnoresKeyPresses);
            (*mark)->setVisible (true);
            (*mark)->armed = true;
            (*mark)->since = juce::Time::getMillisecondCounter();
        });
        for (int i = 0; i < 300 && ! *shown && ! stopping; ++i)
        {
            juce::Thread::sleep (10);
            on ([mark, shown] { *shown = *mark != nullptr && displayShows (**mark); });
        }
        on ([mark] { mark->reset(); });
    }
    if (! *shown && ! stopping) std::printf ("      THE DISPLAY DID NOT ANSWER\n");
}

/** After a step that changed the order of the windows: once, and not for the steps that this itself takes. */
inline void displayFollows (const std::function<void (std::function<void()>)>& on, const std::atomic<bool>& stopping)
{
    static thread_local bool inside = false;
    if (inside) return;
    inside = true;
    systemHasSpoken (on, stopping);
    inside = false;
}

/** For a self-test with a thread of its own; `on` runs a function on the message thread and waits for it. */
inline std::string bringThere (const std::function<void (std::function<void()>)>& on, const std::function<Target()>& target, const std::atomic<bool>& stopping)
{
    auto b = std::make_shared<Bring>();
    systemHasSpoken (on, stopping);                                  // what lies in front now, not what did before the last step
    for (bool sure = false; ! stopping;)
    {
        auto s = std::make_shared<Bring::State> (Bring::State::waiting);
        on ([b, s, &target] { *s = b->ask (target()); });
        if (*s == Bring::State::done)
        {
            if (sure || b->outOfReach) break;
            systemHasSpoken (on, stopping);
            sure = true;                                             // and it must still be there after that
            continue;
        }
        if (sure) std::printf ("      a late message of the system changed what lies in front; brought there again\n");
        sure = false;
        juce::Thread::sleep (15);
    }
    return b->leftover;
}

/** The hand on the mouse. It moves no window: that is a step of its own, before (Bring). A press that reaches nothing is said, with every
    window that lies there; with the variable it is not sent either, as on that Mac. */
class Hand
{
public:
    bool goes (juce::Component& top, juce::Point<float> at, bool buttons)
    {
        if (buttons && down) return ! lost;
        const bool was = std::exchange (down, buttons), wasLost = std::exchange (lost, false);
        if (was && ! buttons) return ! wasLost;                      // let go, where it is
        if (reached (top, at)) return true;
        if (buttons)
        {
            const auto p = top.localPointToGlobal (at);
            std::printf ("the mouse does not reach %d, %d of the display (%s)\n%s", (int) p.x, (int) p.y, top.getName().toRawUTF8(), windowsAt (p, &top).text.c_str());
            std::fflush (stdout);
        }
        lost = buttons && (pretended() || LateOrder::lag() > 0);
        return ! lost;
    }
private:
    bool down = false, lost = false;
};

/** No step of a self-test starts while another one runs (run 282: a message loop run inside a step started the same step again, which
    deleted the window that the outer one went on with). */
class OneStep
{
public:
    explicit OneStep (bool& running) : flag (running), first (! std::exchange (running, true)) {}
    ~OneStep() { if (first) flag = false; }
    bool alone() const { return first; }
    static constexpr const char* fault = "a step of the self-test started while another one was running";
private:
    bool& flag;
    const bool first;
};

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
