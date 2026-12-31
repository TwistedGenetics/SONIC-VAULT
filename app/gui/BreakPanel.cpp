#include "BreakPanel.h"
#include "BreakOutSheet.h"
#include <algorithm>
#include <cmath>

namespace sv::gui {

using namespace breakui;
using breaks::BreakView;
using Part = BreakView::Part;
using Key = BreakView::Key;
using editor::gui::drawText;
using editor::gui::measureText;

// ---------------------------------------------------------------------------------------------- the waveform
namespace {
constexpr float waveLeft = 50, waveRight = 60, columnStep = 1.5f;
float tagSize (int width) { return width > 1400 ? 21.f : 18.f; }
} // namespace

void BreakWave::setSource (std::shared_ptr<const render::SourcePcm> p, std::shared_ptr<const waveform::Levels> l)
{
    pcm = p;
    probe.setSource (std::move (p), std::move (l));
    columns.clear();
}

void BreakWave::show (const breaks::BreakView& v)
{
    if (! (part == v.region())) columns.clear();
    part = v.region();
    auto g = v.grid (breaks::Division::beat);
    beats = g ? std::move (*g) : std::vector<breaks::GridLine> {};
    starts = v.starts();
    repaint();
}

void BreakWave::measure()
{
    const int n = (int) std::ceil ((float) getWidth() / columnStep);
    const double perPixel = (double) part.length() / std::max (1.0, (double) getWidth() - waveLeft - waveRight);
    const double from = (double) part.start - waveLeft * perPixel, step = perPixel * columnStep;
    columns.assign ((std::size_t) n, { 0.f, 0.f });
    // only the columns that hold sound are asked for
    const int first = std::max (0, (int) std::ceil (-from / step)), last = std::min (n, (int) std::floor (((double) part.sourceFrames - from) / step));
    if (last <= first || ! pcm) return;
    probe.setView (from + first * step, from + last * step);
    for (int c = first; c < last; ++c)
        for (int ch = 0; ch < (int) pcm->channels.size(); ++ch)
        {
            const auto r = probe.columnRange (ch, c - first, last - first);
            auto& to = columns[(std::size_t) c];
            to = ch == 0 ? r : std::pair { std::min (to.first, r.first), std::max (to.second, r.second) };
        }
}

void BreakWave::paint (juce::Graphics& g)
{
    const auto& C = EdTheme::colours();
    const auto all = getLocalBounds().toFloat();
    g.setColour (C.well);
    g.fillRoundedRectangle (all, 8);
    if (part.length() <= 0 || getWidth() < 200) return;
    if (columns.empty()) measure();
    const float t = tagSize (getWidth()), top = t + 16, bottom = all.getHeight() - t - 18, mid = (top + bottom) / 2, amp = (bottom - top) / 2 - 3;
    const float right = all.getWidth() - waveRight, wide = right - waveLeft;
    const auto x = [&] (std::int64_t frame) { return waveLeft + (float) ((double) (frame - part.start) / (double) part.length()) * wide; };
    {
        juce::Graphics::ScopedSaveState clip (g);
        juce::Path round;
        round.addRoundedRectangle (all, 8);
        g.reduceClipRegion (round);
        for (std::size_t c = 0; c < columns.size(); ++c)
        {
            const float at = (float) c * columnStep, hi = juce::jlimit (-1.f, 1.f, columns[c].second), lo = juce::jlimit (-1.f, 1.f, columns[c].first);
            g.setColour (at >= waveLeft && at < right ? C.waveOverview : C.keyWhiteBorder);
            g.fillRect (at - 0.6f, mid - hi * amp - 1, 1.2f, (hi - lo) * amp + 2);
        }
    }
    const auto drawLine = [&] (float at, float thick, juce::Colour c) { g.setColour (c); g.fillRect (at - thick / 2, top, thick, bottom - top); };
    for (auto s : starts)
        if (std::none_of (beats.begin(), beats.end(), [s] (const auto& b) { return b.at.value == s; })) drawLine (x (s), 1.5f, C.sel);
    // so many beats that their lines would run into each other: only the bars
    const float beatWidth = beats.size() > 1 ? wide / (float) (beats.size() - 1) : wide;
    const float label = measureText ("64.4", t, EdWeight::medium) + 14;
    const int everyBar = std::max (1, (int) std::ceil (label / (beatWidth * breaks::beatsPerBar)));
    for (const auto& b : beats)
    {
        const bool bar = b.level == breaks::Division::bar, end = &b == &beats.back();
        if (! bar && beatWidth < 6) continue;
        drawLine (x (b.at.value), bar ? 3.f : 2.f, bar ? C.ink : C.sky);
        if (end || (bar ? (b.bar - 1) % everyBar != 0 : beatWidth < label)) continue;
        const auto words = bar ? std::to_string (b.bar) : std::to_string (b.bar) + "." + std::to_string (b.beat);
        drawText (g, words, { x (b.at.value) + 6, 2, label + 20, t + 10 }, bar ? t + 3 : t, bar ? EdWeight::bold : EdWeight::medium, bar ? C.ink : C.ink2);
    }
    if (starts.size() < 2) return;
    const float px = starts.size() > 24 ? std::max (16.f, t - 1) : t;
    float free = 0;
    for (std::size_t i = 0; i < starts.size(); ++i)
    {
        const auto words = std::to_string (i + 1);
        const float middle = (x (starts[i]) + x (i + 1 < starts.size() ? starts[i + 1] : part.end)) / 2, w = std::max (px * 1.6f, measureText (words, px, EdWeight::bold) + 8);
        if (middle - w / 2 < free) continue;                     // no room for this number
        const juce::Rectangle<float> box (middle - w / 2, bottom + 6, w, t + 8);
        g.setColour (C.sliceTab);
        g.fillRoundedRectangle (box, 5);
        drawText (g, words, box, px, EdWeight::bold, C.ink, juce::Justification::centred);
        free = box.getRight() + 3;
    }
}

// ---------------------------------------------------------------------------------------------- the view
BreakPanel::BreakPanel (breaks::BreakView& v, editor::EditSession& s, std::shared_ptr<const render::SourcePcm> pcm, std::shared_ptr<const waveform::Levels> levels) : state (v), session (s)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setTitle ("Break");
    wave.setSource (std::move (pcm), std::move (levels));
    addAndMakeVisible (wave);
    for (auto p : BreakView::order())
    {
        auto& c = part (p);
        addAndMakeVisible (c);
        c.addKeyListener (&keys);
    }
    addChildComponent (project);
    project.addKeyListener (&keys);
    close.setText ("\u2715 Close", "Close");
    less.setText ("\u2212", BreakView::nameOf (Part::barsLess));
    more.setText ("+", BreakView::nameOf (Part::barsMore));
    views.setChosen (1);
    views.onChoose = [this] (int i) { if (i == 0) did (BreakView::Action::showEdit); };
    undo.onPress = [this] { if (leaveSheet()) press (Part::undo); };
    close.onPress = [this] { press (Part::close); };
    less.onPress = [this] { commitBars(); press (Part::barsLess); };
    more.onPress = [this] { commitBars(); press (Part::barsMore); };
    slices.onChoose = [this] (int i) { static const breaks::SliceChoice all[] = { breaks::SliceChoice::hits, breaks::SliceChoice::eighth, breaks::SliceChoice::sixteenth }; commitBars(); done (state.choose (all[i])); };
    source.onChoose = [this] (int i) { commitTarget(); state.setTargetChoice (i == 0 ? breaks::TargetChoice::typed : breaks::TargetChoice::project); done (true); };
    project.onPress = [this] { listProjects(); };
    play.onPress = [this] { press (Part::play); };
    breakOut.onPress = [this] { commitBars(); press (Part::breakOut); };
    bars.setInputRestrictions (3, "0123456789");
    target.setInputRestrictions (9, "0123456789.");
    bars.onReturnKey = [this] { commitBars(); };
    bars.onFocusLost = [this] { if (! updating) commitBars(); };
    target.onReturnKey = [this] { commitTarget(); };
    target.onFocusLost = [this] { if (! updating) commitTarget(); };
    target.onTextChange = [this] { if (! updating) { state.typeTarget (target.getText().toStdString()); repaint(); } };      // the line below follows the typing
    update();
    startTimer (100);
}

BreakPanel::~BreakPanel()
{
    updating = true;                                            // a field that loses the keyboard now sets nothing
    stopTimer();
    over.reset();
}

juce::Component& BreakPanel::part (Part p)
{
    switch (p)
    {
        case Part::views: return views;
        case Part::undo: return undo;
        case Part::close: return close;
        case Part::barsLess: return less;
        case Part::bars: return bars;
        case Part::barsMore: return more;
        case Part::slices: return slices;
        case Part::target: return source;
        case Part::tempo: return state.targetChoice() == breaks::TargetChoice::typed ? static_cast<juce::Component&> (target) : project;
        case Part::play: return play;
        case Part::breakOut: break;
    }
    return breakOut;
}

juce::Rectangle<int> BreakPanel::choiceBounds (Part p, int option)
{
    auto* c = dynamic_cast<Choices*> (&part (p));
    return c != nullptr ? c->bounds (option).toNearestInt() : juce::Rectangle<int> {};
}

std::vector<std::pair<std::string, juce::Component*>> BreakPanel::controls()
{
    std::vector<std::pair<std::string, juce::Component*>> all;
    for (auto p : BreakView::order()) all.push_back ({ BreakView::nameOf (p), &part (p) });
    return all;
}

void BreakPanel::focusFirst() { if (over) over->focusFirst(); else if (state.bars() == 0) bars.grabKeyboardFocus(); else slices.grabKeyboardFocus(); }

std::size_t BreakPanel::stamp() const
{
    std::size_t h = session.undoDepth() * 1000003u + session.slices().size();
    const auto mix = [&h] (std::int64_t v) { h = h * 1099511628211ull + (std::size_t) v; };
    for (auto s : session.slices()) mix (s);
    mix (session.recipe().region.startFrame);
    mix (session.recipe().region.endFrame);
    for (char c : session.undoLabel()) mix (c);
    return h;
}

void BreakPanel::timerCallback()
{
    if (shown != stamp()) message.clear();                      // it was about the edit as it was
    if (shown != stamp() || laidOutFor != seenHeight()) update();                             // Undo by its shortcut, or from the main window
    if (const bool now = playing && playing(); now != playingShown) { playingShown = now; play.setText (now ? "\u25A0 Stop" : "\u25B6 Play original", now ? "Stop" : "Play original"); }
}

void BreakPanel::update()
{
    const juce::ScopedValueSetter<bool> quiet (updating, true);
    state.refresh();
    shown = stamp();
    undo.setText (state.canUndo() ? "\u21B6 " + state.undoText() : "\u21B6 Undo", state.undoText());
    undo.setAvailable (state.canUndo());
    undo.setTooltip (u (state.undoText()));
    play.setText (playingShown ? "\u25A0 Stop" : "\u25B6 Play original", playingShown ? "Stop" : "Play original");
    less.setAvailable (state.canStep (-1));
    more.setAvailable (state.canStep (1));
    if (! bars.hasKeyboardFocus (true) || bars.getText().getIntValue() != state.bars()) bars.setText (state.bars() > 0 ? juce::String (state.bars()) : juce::String(), false);
    const auto c = state.choice();
    slices.setChosen (c == breaks::SliceChoice::hits ? 0 : c == breaks::SliceChoice::eighth ? 1 : c == breaks::SliceChoice::sixteenth ? 2 : -1);
    slices.setAvailable (1, state.canChoose (breaks::SliceChoice::eighth));
    slices.setAvailable (2, state.canChoose (breaks::SliceChoice::sixteenth));
    const bool typed = state.targetChoice() == breaks::TargetChoice::typed;
    source.setChosen (typed ? 0 : 1);
    target.setVisible (typed);
    project.setVisible (! typed);
    if (target.getText().toStdString() != state.typedText()) target.setText (u (state.typedText()), false);
    project.setText (state.project() < 0 ? "Song project \u25BE" : state.projects()[(std::size_t) state.project()].project->name + " \u25BE", BreakView::nameOf (Part::tempo));
    project.setAvailable (! state.projects().empty());
    breakOut.setText (state.breakOutText());
    breakOut.setAvailable (state.whyNoBreakOut().empty());
    breakOut.setTooltip (u (state.whyNoBreakOut()));
    wave.show (state);
    resized();
    repaint();
}

// ---- what a press does
void BreakPanel::done (bool ok)
{
    message = ok ? std::string() : state.refusal();
    const bool edited = shown != stamp();
    update();
    if (edited && onEdited) onEdited();
}

void BreakPanel::press (Part p, Key k) { did (state.key (p, k)); }

void BreakPanel::did (BreakView::Action a)
{
    const juce::Component::SafePointer<BreakPanel> safe (this);
    done (a != BreakView::Action::none || state.refusal().empty());
    if (safe == nullptr) return;
    switch (a)
    {
        case BreakView::Action::showEdit: if (leaveSheet() && onShowEdit) onShowEdit(); return;
        case BreakView::Action::close: if (onClose) onClose(); return;
        case BreakView::Action::play: if (onPlay) onPlay(); return;
        case BreakView::Action::breakOut: openSheet(); return;
        case BreakView::Action::none: case BreakView::Action::done: return;
    }
}

void BreakPanel::commitBars()
{
    const auto t = bars.getText().trim();
    if (t.isEmpty() || t.getIntValue() == state.bars()) { if (state.bars() > 0 && t.isEmpty()) update(); return; }
    const bool ok = state.setBarsText (t.toStdString());
    if (! ok) { const juce::ScopedValueSetter<bool> quiet (updating, true); bars.setText (state.bars() > 0 ? juce::String (state.bars()) : juce::String(), false); }
    done (ok);
}

void BreakPanel::commitTarget() { if (target.isVisible()) done (state.typeTarget (target.getText().toStdString())); }

void BreakPanel::listProjects()
{
    if (state.projects().empty()) { message = state.targetText(); repaint(); return; }
    juce::PopupMenu menu;
    for (int i = 0; i < (int) state.projects().size(); ++i)
    {
        const auto& t = state.projects()[(std::size_t) i];
        menu.addItem (i + 1, u (t.project->name + ", " + breaks::bpmText (t.bpm) + " BPM"), true, i == state.project());
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&project).withMinimumWidth (project.getWidth()).withStandardItemHeight (m.ctl),
                        [safe = juce::Component::SafePointer<BreakPanel> (this)] (int r) { if (safe != nullptr && r > 0) { safe->state.chooseProject (r - 1); safe->done (true); } });
}

bool BreakPanel::openSheet()
{
    if (over || ! makeSheet) return false;
    std::string why;
    auto made = makeSheet (why);
    if (! made) { message = why; repaint(); return false; }
    over = std::move (made);
    over->onDone = [safe = juce::Component::SafePointer<BreakPanel> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeSheet(); }); };
    addAndMakeVisible (*over);
    resized();
    over->focusFirst();
    return true;
}

bool BreakPanel::leaveSheet()
{
    if (over && over->isWriting()) return false;
    closeSheet();
    return true;
}

void BreakPanel::closeSheet()
{
    if (! over) return;
    over.reset();
    breakOut.grabKeyboardFocus();
    update();
}

// ---- keyboard
bool BreakPanel::takeKey (const juce::KeyPress& k, juce::Component& c)
{
    const auto& all = BreakView::order();
    const auto it = std::find_if (all.begin(), all.end(), [&] (Part p) { return &part (p) == &c; });
    if (it == all.end()) return false;
    const auto p = *it;
    const bool field = p == Part::bars || (p == Part::tempo && &c == &target);
    if (k.isKeyCode (juce::KeyPress::tabKey))
    {
        if (over) { over->focusFirst(); return true; }
        part (BreakView::next (p, k.getModifiers().isShiftDown())).grabKeyboardFocus();
        return true;
    }
    if (k.getModifiers().isAnyModifierKeyDown()) return false;
    const auto arrow = k.isKeyCode (juce::KeyPress::leftKey) ? Key::left : k.isKeyCode (juce::KeyPress::rightKey) ? Key::right : k.isKeyCode (juce::KeyPress::upKey) ? Key::up
                     : k.isKeyCode (juce::KeyPress::downKey) ? Key::down : Key::press;
    if (arrow == Key::press)
    {
        if (field && k.isKeyCode (juce::KeyPress::escapeKey)) { const juce::ScopedValueSetter<bool> quiet (updating, true); bars.setText (state.bars() > 0 ? juce::String (state.bars()) : juce::String(), false); target.setText (u (state.typedText()), false); return true; }
        return false;                                           // Return and Space are the control's own
    }
    if (field && (arrow == Key::left || arrow == Key::right)) return false;    // the text cursor
    if (p == Part::bars) commitBars();
    press (p, arrow);
    return true;
}

bool BreakPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress (juce::KeyPress::spaceKey)) { if (over == nullptr && onPlay) onPlay(); return true; }
    if (k.isKeyCode (juce::KeyPress::tabKey)) { focusFirst(); return true; }
    if (over && k.getModifiers().isCommandDown()) return true;                  // Undo under an open question would change what it is about
    // the Edit view's letters play notes: not from here
    return ! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown() && ! k.getModifiers().isAltDown();
}

// ---- layout and drawing
std::function<int()> BreakPanel::displayHeight = []
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d != nullptr ? d->userBounds.toNearestInt().getHeight() : 0;
};

int BreakPanel::seenHeight() const
{
    const auto* top = getTopLevelComponent();
    const int display = displayHeight();
    if (display <= 0 || top == nullptr || top->getPeer() == nullptr) return getHeight();
    constexpr int titleBar = 32, least = 620;                    // the system's, as EditorHost::scaleFor; and what the Break Out screen needs
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor() / top->getDesktopScaleFactor();      // the app's units to this window's
    const int room = (int) ((float) display * k) - titleBar - top->getLocalPoint (this, juce::Point<int>()).y;
    return juce::jlimit (std::min (least, getHeight()), getHeight(), room);
}

void BreakPanel::resized()
{
    const int w = getWidth(), h = laidOutFor = seenHeight();
    if (w <= 0) return;
    m = Metrics::of (w);
    // the bar at the top
    for (auto* b : { &undo, &close }) b->setTextSize (topText);
    views.setTextSize (topText);
    int x = w - 16;
    for (juce::Component* c : { static_cast<juce::Component*> (&close), static_cast<juce::Component*> (&undo), static_cast<juce::Component*> (&views) })
    {
        const int cw = c == &close ? close.wanted() : c == &undo ? undo.wanted() : views.wanted();
        c->setBounds (x - cw, (topHeight - 2 - topControl) / 2, cw, topControl);
        x -= cw + 12;
    }
    if (over) over->setBounds (0, topHeight, w, h - topHeight);
    line = { 16, topHeight + 10, w - 32, (int) m.line() };
    foot = { 0, h - m.ctl - 24, w, m.ctl + 24 };
    for (auto* b : { &less, &more, &project, &play, &breakOut }) b->setTextSize (m.body);
    for (auto* c : { &slices, &source }) c->setTextSize (m.body);
    // the three cards: 1 to 1.02 to 1.42, 10 px apart
    const int cardH = m.pad * 2 + (int) std::lround (m.head * 1.29f) + 10 + m.ctl + 10 + (int) m.line() + 10 + m.ctl + 10 + m.ctl;
    const float unit = (float) (w - 28 - 20) / 3.44f;
    const int top = foot.getY() - 10 - cardH;
    const float share[] = { 1, 1.02f, 1.42f };
    float cx = 14;
    for (int i = 0; i < 3; ++i) { cards[i] = juce::Rectangle<float> (cx, (float) top, unit * share[i], (float) cardH).toNearestInt(); cx += unit * share[i] + 10; }
    wave.setBounds (14, line.getBottom() + 10, w - 28, top - 10 - line.getBottom() - 10);
    const int row = top + m.pad + (int) std::lround (m.head * 1.29f) + 10;
    {
        int at = cards[0].getX() + m.pad + (int) std::ceil (measureText ("This part is", m.body, EdWeight::regular)) + 10;
        less.setBounds (at, row, m.ctl + 4, m.ctl);
        bars.setBounds (less.getRight() + 10, row, (int) (m.head * 2.7f), m.ctl);
        more.setBounds (bars.getRight() + 10, row, m.ctl + 4, m.ctl);
        bars.setTextSize (m.head);
    }
    slices.setBounds (cards[1].getX() + m.pad, row, slices.wanted(), m.ctl);
    source.setBounds (cards[2].getX() + m.pad, row, source.wanted(), m.ctl);
    target.setBounds (source.getRight() + 10, row, (int) (m.head * 5.6f), m.ctl);
    target.setTextSize (m.head);
    project.setBounds (source.getRight() + 10, row, std::min (project.wanted (13), cards[2].getRight() - m.pad - source.getRight() - 10), m.ctl);
    const int fy = foot.getY() + (foot.getHeight() - m.ctl) / 2 + 1;
    breakOut.setBounds (w - 14 - breakOut.wanted(), fy, breakOut.wanted(), m.ctl);
    play.setBounds (breakOut.getX() - 12 - play.wanted(), fy, play.wanted(), m.ctl);
}

void BreakPanel::paint (juce::Graphics& g)
{
    const auto& C = EdTheme::colours();
    g.fillAll (C.base);
    // the bar at the top
    g.setColour (C.panel);
    g.fillRect (0, 0, getWidth(), topHeight - 2);
    g.setColour (C.well);
    g.fillRect (0, topHeight - 2, getWidth(), 2);
    paintMark (g, { 16, (topHeight - 2 - 20) / 2.f, 32, 20 }, C.sel);
    {
        const std::string chip = "Source is only read";
        const float room = (float) views.getX() - 12 - 60, tag = tagWidth (chip), name = measureText (state.name(), 20, EdWeight::bold) + 2;
        const bool chipFits = room - tag - 12 >= std::min (name, 180.f);
        const float nameW = std::min (name, chipFits ? room - tag - 12 : room);
        drawText (g, state.name(), { 60, 0, nameW, topHeight - 2 }, 20, EdWeight::bold, C.ink);
        if (chipFits) drawTag (g, chip, { 60 + nameW + 12, (topHeight - 2 - 28) / 2.f, tag, 28 }, safe());
    }
    if (over) return;
    // the selected part, and what the lines mean
    {
        const auto r = line.toFloat();
        const auto choice = state.choice();
        const std::string third = choice == breaks::SliceChoice::sixteenth ? "1/16" : choice == breaks::SliceChoice::eighth ? "1/8" : "slice";
        const std::pair<std::string, juce::Colour> legend[] = { { third, C.sel }, { "beat", C.sky }, { "bar", C.ink } };
        float x = r.getRight();
        for (const auto& [words, colour] : legend)
        {
            const float w = measureText (words, m.body, EdWeight::regular);
            drawText (g, words, { x - w, r.getY(), w + 1, r.getHeight() }, m.body, EdWeight::regular, C.ink);
            g.setColour (colour);
            g.fillRoundedRectangle (x - w - 11, r.getCentreY() - 9, 4, 18, 2);
            x -= w + 11 + 18;
        }
        const float end = drawWords (g, { { "Selected part ", EdWeight::bold, C.ink }, { state.partText(), EdWeight::regular, C.ink } }, r.withRight (x), m.body);
        drawWords (g, { { state.formatText(), EdWeight::regular, C.ink2 } }, { end + 18, r.getY(), std::max (0.f, x - end - 18), r.getHeight() }, m.body);
    }
    static const char* titles[] = { "Original tempo", "Slices", "Target tempo" };
    for (int i = 0; i < 3; ++i)
    {
        const auto r = cards[i].toFloat();
        g.setColour (C.panel);
        g.fillRoundedRectangle (r, 8);
        const float d = m.head * 1.29f;
        const juce::Rectangle<float> dot (r.getX() + (float) m.pad, r.getY() + (float) m.pad, d, d);
        g.setColour (C.raised);
        g.fillEllipse (dot);
        drawText (g, std::to_string (i + 1), dot, std::max (16.f, m.head * 0.86f), EdWeight::bold, C.ink, juce::Justification::centred);
        drawText (g, titles[i], { dot.getRight() + 9, dot.getY(), r.getRight() - dot.getRight() - 9, d }, m.head, EdWeight::bold, C.ink);
    }
    const auto inner = [&] (int i) { return cards[i].toFloat().reduced ((float) m.pad, 0); };
    const float under = (float) bars.getBottom() + 10, big = m.big * 1.05f;
    // 1
    drawText (g, "This part is", { inner (0).getX(), (float) bars.getY(), (float) less.getX() - inner (0).getX(), (float) m.ctl }, m.body, EdWeight::regular, C.ink);
    drawText (g, "bars", { (float) more.getRight() + 10, (float) bars.getY(), inner (0).getRight() - (float) more.getRight() - 10, (float) m.ctl }, m.body, EdWeight::regular, C.ink);
    const auto number = [&] (const juce::Rectangle<float>& r, const std::string& n, const std::string& unit)
    {
        drawText (g, n, { r.getX(), under, r.getWidth(), big }, m.big, EdWeight::bold, C.ink);
        const float w = measureText (n + " ", m.big, EdWeight::bold);
        drawText (g, unit, { r.getX() + w, under + m.big * 0.26f, r.getWidth() - w, big * 0.8f }, m.body, EdWeight::semibold, C.ink2);
    };
    number (inner (0), state.tempoText(), "BPM");
    wrapWords (&g, { { state.tempoNote(), EdWeight::regular, C.ink2 } }, inner (0).getX(), under + big + 10, inner (0).getWidth(), m.body);
    // 2
    number (inner (1), std::to_string (state.sliceCount()), state.sliceCount() == 1 ? "slice" : "slices");
    wrapWords (&g, { { state.sliceNote(), EdWeight::regular, C.ink2 } }, inner (1).getX(), under + big + 10, inner (1).getWidth(), m.body);
    // 3
    if (target.isVisible()) drawText (g, "BPM", { (float) target.getRight() + 10, (float) target.getY(), 60, (float) m.ctl }, m.body, EdWeight::regular, C.ink);
    const auto note = state.targetNote();
    auto r = inner (2);
    drawWords (g, { { state.targetText() + (note.empty() ? "" : " "), note.empty() ? EdWeight::regular : EdWeight::bold, note.empty() ? C.ink2 : C.ink }, { note, EdWeight::regular, C.ink2 } }, { r.getX(), under, r.getWidth(), m.line() }, m.body);
    float y = under + m.line() + 10;
    for (const auto& way : state.ways())
    {
        const juce::Rectangle<float> box (r.getX(), y, r.getWidth(), (float) m.ctl);
        if (way.available) { g.setColour (C.well); g.fillRoundedRectangle (box, 8); }
        g.setColour (C.line);
        if (way.available) g.drawRoundedRectangle (box.reduced (0.5f), 8, 1);
        else
        {
            juce::Path p, dashed;
            p.addRoundedRectangle (box.reduced (0.5f), 8);
            const float dash[] = { 5, 4 };
            juce::PathStrokeType (1).createDashedStroke (dashed, p, dash, 2);
            g.fillPath (dashed);
        }
        const float tag = tagWidth (way.badge);
        drawText (g, way.name, box.withTrimmedLeft (13).withTrimmedRight (tag + 22), m.body, EdWeight::semibold, way.available ? C.ink : C.ink2);
        drawTag (g, way.badge, { box.getRight() - 13 - tag, box.getCentreY() - 14, tag, 28 }, way.available ? safe() : warn());
        y += (float) m.ctl + 10;
    }
    // the bar at the foot
    g.setColour (C.panel);
    g.fillRect (foot.withBottom (getHeight()));
    g.setColour (C.well);
    g.fillRect (foot.withHeight (2));
    const auto left = juce::Rectangle<int>::leftTopRightBottom (14, foot.getY() + 2, play.getX() - 12, foot.getBottom()).toFloat();
    if (message.empty()) drawText (g, "Making slices is one Undo step.", left, m.body, EdWeight::regular, C.ink2);
    else
    {
        const float high = wrapWords (nullptr, { { message, EdWeight::semibold, warn().ink } }, 0, 0, left.getWidth(), m.body);
        wrapWords (&g, { { message, EdWeight::semibold, warn().ink } }, left.getX(), left.getCentreY() - high / 2, left.getWidth(), m.body);
    }
}

void BreakPanel::paintOverChildren (juce::Graphics& g) { if (over == nullptr) paintFocus (g, *this); }

} // namespace sv::gui
