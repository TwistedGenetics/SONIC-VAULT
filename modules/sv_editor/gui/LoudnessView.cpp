#include "LoudnessView.h"
#include <cmath>

namespace sv::editor::gui {

namespace {

juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
void write (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setColour (c);
    g.setFont (Theme::font (px, w));
    g.drawText (u8 (s), r, j, false);
}
/** The warning sign: a triangle 18 wide and 16 high. */
void sign (juce::Graphics& g, float x, float cy)
{
    juce::Path p;
    p.addTriangle (x, cy + 8, x + 9, cy - 8, x + 18, cy + 8);
    g.setColour (Theme::colours().amber);
    g.fillPath (p);
}
/** Text with **bold** parts. */
void rich (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c, juce::Colour strong)
{
    bool bold = false;
    float x = r.getX();
    for (std::size_t at = 0; at <= s.size();)
    {
        const auto end = std::min (s.find ("**", at), s.size());
        const auto part = s.substr (at, end - at);
        const auto weight = bold ? Weight::bold : w;
        const float width = measureText (part, px, weight);
        write (g, part, { x, r.getY(), width + 2, r.getHeight() }, px, weight, bold ? strong : c);
        x += width;
        bold = ! bold;
        at = end + 2;
    }
}
std::vector<std::string> wrap (const std::string& text, float w, float px, Weight weight)
{
    std::vector<std::string> lines { "" };
    for (const auto& word : juce::StringArray::fromTokens (u8 (text), " ", ""))
    {
        const auto longer = lines.back() + (lines.back().empty() ? "" : " ") + word.toStdString();
        if (! lines.back().empty() && measureText (longer, px, weight) > w) lines.push_back (word.toStdString()); else lines.back() = longer;
    }
    return lines;
}
void ring (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setColour (Theme::colours().ink);
    g.drawRoundedRectangle (r.reduced (1), radius, 2.f);
}

} // namespace

// ------------------------------------------------------------------------------------------ a line
LoudLineView::LoudLineView (juce::String name)
{
    setName (name);
    setMouseClickGrabsKeyboardFocus (false);        // a click leaves the computer's keys to the notes, as every other control here does
}

void LoudLineView::setLine (const LoudLine& l)
{
    if (l == shown) return;
    shown = l;
    setTooltip (u8 (l.tooltip));
    setWantsKeyboardFocus (hasAction());
    setMouseCursor (hasAction() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    setTitle (u8 (l.text + (l.note.empty() ? "" : ", " + l.note)));
    setDescription (u8 (l.tooltip));
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
    repaint();
}

juce::Rectangle<float> LoudLineView::buttonBounds() const
{
    if (shown.button.empty()) return {};
    const float w = measureText (shown.button, 15, Weight::semibold) + 20;
    return { (float) getWidth() - 10 - w, ((float) getHeight() - 26) / 2, w, 26 };
}

bool LoudLineView::fits() const
{
    const float from = 11 + (shown.look == LoudLine::Look::warning ? 26.f : 0.f);
    const float right = ! shown.button.empty() ? buttonBounds().getX() - 6 : shown.note.empty() ? (float) getWidth() - 8 : (float) getWidth() - 18 - measureText (shown.note, 15, Weight::semibold);
    return from + measureText (shown.text, 18, Weight::bold) <= right;
}

void LoudLineView::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    const bool warn = shown.look == LoudLine::Look::warning;
    g.setColour (warn ? C.warnBg : C.well);
    g.fillRoundedRectangle (r, 7.f);
    g.setColour (warn ? C.amber : C.line);
    g.drawRoundedRectangle (r.reduced (warn ? 1.f : 0.5f), 7.f, warn ? 2.f : 1.f);
    float x = 11;
    if (warn) { sign (g, x, r.getCentreY()); x += 26; }
    const auto ink = warn ? C.warnInk : shown.look == LoudLine::Look::quiet ? C.ink2 : C.ink;
    write (g, shown.text, r.withLeft (x), 18, Weight::bold, ink);
    if (! shown.note.empty()) write (g, shown.note, r.withTrimmedRight (11), 15, Weight::semibold, warn ? C.warnInk : C.ink2, juce::Justification::centredRight);
    if (const auto b = buttonBounds(); ! b.isEmpty())
    {
        g.setColour (C.raised);
        g.fillRoundedRectangle (b, 7.f);
        g.setColour (C.line);
        g.drawRoundedRectangle (b.reduced (0.5f), 7.f, 1.f);
        write (g, shown.button, b, 15, Weight::semibold, C.ink, juce::Justification::centred);
        if (hasKeyboardFocus (false)) ring (g, b, 7.f);
    }
    else if (hasKeyboardFocus (false)) ring (g, r, 7.f);
}

void LoudLineView::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().toFloat().contains (e.position) || ! onAction) return;
    if (shown.details || buttonBounds().contains (e.position)) onAction();        // the Peak line as a whole opens the details; Clear is its button only
}

bool LoudLineView::keyPressed (const juce::KeyPress& k)
{
    if (! hasAction() || ! onAction || ! (k == juce::KeyPress (juce::KeyPress::returnKey) || k == juce::KeyPress (juce::KeyPress::spaceKey))) return false;
    onAction();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> LoudLineView::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { if (hasAction() && onAction) onAction(); }));
}

// ------------------------------------------------------------------------------------------ the box
LoudPanel::LoudPanel()
{
    setWantsKeyboardFocus (true);
    setVisible (false);
    setName ("loudness");
}

void LoudPanel::showDetails (const LoudDetails& d, juce::Point<int> bottomLeft, bool canTurnDown)
{
    question = false;
    title = d.title;
    anchor = bottomLeft;
    lines.clear();
    lines.push_back ({ {}, "It may clip or distort, depending on the device and the gain.", 16, 22, 8 });
    for (const auto& [left, right] : d.rows) lines.push_back ({ left, right, 16, 24, 0 });
    buttons.clear();
    if (canTurnDown) buttons.push_back ({ Choice::fit, "Turn Down to Fit", true, {}, {} });
    buttons.push_back ({ Choice::cancel, "Close", false, {}, {} });
    focused = (int) buttons.size() - 1;
    setTitle (u8 (title));
    setVisible (true);
    toFront (false);
    layout();
    grabKeyboardFocus();
    repaint();
}

void LoudPanel::showQuestion (const LoudQuestion& q, bool offersFit)
{
    question = true;
    title = q.title;
    lines.clear();
    const auto add = [this] (const std::string& t, Weight w, bool dim)
    {
        const auto all = wrap (t, 560 - 40, 17, w);
        for (std::size_t i = 0; i < all.size(); ++i) lines.push_back ({ {}, all[i], 17, 24, i + 1 == all.size() ? 10.f : 0.f, w, dim });
    };
    add (q.says, Weight::regular, false);
    add (q.advice, Weight::bold, false);
    if (! q.fit.empty()) add (q.fit, Weight::regular, true);
    lines.back().gap = 0;
    buttons.clear();
    buttons.push_back ({ Choice::cancel, "Cancel", false, {}, {} });
    buttons.push_back ({ Choice::playAnyway, "Play Anyway", false, {}, {} });
    if (offersFit) buttons.push_back ({ Choice::fit, "Turn Down to Fit", true, q.canFit ? std::string() : q.fit, {} });
    focused = 0;                                       // Cancel: Space, pressed again out of habit, does not play it
    setTitle (u8 (title));
    setDescription (u8 (q.says + " " + q.advice + " " + q.fit));
    setVisible (true);
    toFront (false);
    layout();
    if (isShowing() && ! isCurrentlyModal (false)) enterModalState (true, nullptr, false);       // everything behind it waits
    repaint();
}

void LoudPanel::close()
{
    if (! isVisible()) return;
    if (isCurrentlyModal (false)) exitModalState (0);
    setVisible (false);
}

void LoudPanel::choose (Choice c)
{
    const bool was = question;
    close();
    if (onChoice) onChoice (was, c);
}

void LoudPanel::layout()
{
    const int side = question ? 20 : 18;
    float text = 0, column = 0, widest = 0;
    if (! question)                                    // a long row makes the box wider, never cut
    {
        for (const auto& l : lines) column = std::max (column, l.left.empty() ? 0.f : measureText (l.left, l.px, Weight::regular) + 14);
        for (const auto& l : lines) widest = std::max (widest, (l.left.empty() ? 0.f : column) + measureText (juce::String::fromUTF8 (l.text.c_str()).replace ("**", "").toStdString(), l.px, Weight::semibold));
    }
    const int w = std::min (question ? 560 : std::max (480, (int) std::ceil (widest) + 36), std::max (0, getWidth() - 16));
    for (const auto& l : lines) text += l.height + l.gap;
    const int head = question ? 58 : 14 + 24 + 6, foot = question ? 1 + 12 + 38 + 12 : 10 + 38 + 16;
    const int h = head + (question ? 32 : 0) + (int) std::ceil (text) + foot;
    box = question ? juce::Rectangle<int> (w, h).withCentre (getLocalBounds().getCentre()) : juce::Rectangle<int> (anchor.x, anchor.y - h, w, h);
    box = box.constrainedWithin (getLocalBounds());
    int x = question ? box.getRight() - side : box.getX() + side;
    const int y = box.getBottom() - (question ? 12 : 16) - 38;
    const auto width = [] (const Button& b) { return (int) std::ceil (measureText (b.text, 16, b.primary ? Weight::bold : Weight::semibold)) + 30; };
    if (question)
        for (auto b = buttons.rbegin(); b != buttons.rend(); ++b) { const int bw = width (*b); x -= bw; b->at = { x, y, bw, 38 }; x -= 10; }
    else
        for (auto& b : buttons) { const int bw = width (b); b.at = { x, y, bw, 38 }; x += bw + 10; }
}

void LoudPanel::resized() { layout(); }

bool LoudPanel::hitTest (int x, int y) { return question || box.contains (x, y); }

juce::Rectangle<int> LoudPanel::buttonBounds (Choice c) const
{
    for (const auto& b : buttons) if (b.choice == c) return b.at;
    return {};
}

juce::String LoudPanel::wording() const
{
    std::string t = title;
    for (const auto& l : lines) t += "\n" + l.left + (l.left.empty() ? "" : ": ") + l.text;
    return u8 (t).replace ("**", "");
}

void LoudPanel::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    if (question) g.fillAll (juce::Colour (0x8C0A0C0F));
    const auto b = box.toFloat();
    const float radius = question ? 12.f : 10.f;
    juce::DropShadow (juce::Colours::black.withAlpha (question ? 0.8f : 0.66f), question ? 40 : 24, { 0, question ? 12 : 8 }).drawForRectangle (g, box);
    g.setColour (C.panel);
    g.fillRoundedRectangle (b, radius);
    g.setColour (question ? C.line : C.amber);
    g.drawRoundedRectangle (b.reduced (question ? 0.5f : 1.f), radius, question ? 1.f : 2.f);
    float y;
    const float x = b.getX() + (question ? 20.f : 18.f), w = b.getWidth() - (question ? 40.f : 36.f);
    if (question)
    {
        sign (g, x, b.getY() + 29);
        write (g, title, { x + 30, b.getY(), w - 30, 58 }, 20, Weight::bold, C.ink);
        g.setColour (C.line);
        g.fillRect (b.getX() + 1, b.getY() + 57, b.getWidth() - 2, 1.f);
        g.fillRect (b.getX() + 1, b.getBottom() - 63, b.getWidth() - 2, 1.f);
        y = b.getY() + 58 + 16;
    }
    else
    {
        write (g, title, { x, b.getY() + 14, w, 24 }, 18, Weight::bold, C.ink);
        y = b.getY() + 14 + 24 + 6;
    }
    float column = 0;
    for (const auto& l : lines) column = std::max (column, l.left.empty() ? 0.f : measureText (l.left, l.px, Weight::regular) + 14);
    for (const auto& l : lines)
    {
        if (l.left.empty()) rich (g, l.text, { x, y, w, l.height }, l.px, l.weight, l.dim ? C.ink2 : C.ink, C.ink);
        else
        {
            write (g, l.left, { x, y, column, l.height }, l.px, Weight::regular, C.ink2);
            rich (g, l.text, { x + column, y, w - column, l.height }, l.px, Weight::regular, C.ink, C.ink);
        }
        y += l.height + l.gap;
    }
    const bool keys = hasKeyboardFocus (true);
    for (std::size_t i = 0; i < buttons.size(); ++i)
    {
        const auto& k = buttons[i];
        const auto r = k.at.toFloat();
        const float dim = k.unavailable.empty() ? 1.f : 0.4f;
        g.setColour ((k.primary ? C.sel : C.raised).withMultipliedAlpha (dim));
        g.fillRoundedRectangle (r, 8.f);
        g.setColour ((k.primary ? C.sel : C.line).withMultipliedAlpha (dim));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.f, 1.f);
        write (g, k.text, r, 16, k.primary ? Weight::bold : Weight::semibold, (k.primary ? C.selInk : C.ink).withMultipliedAlpha (dim), juce::Justification::centred);
        if (keys && (int) i == focused) ring (g, r, 8.f);
    }
}

void LoudPanel::mouseUp (const juce::MouseEvent& e)
{
    for (const auto& b : buttons)
        if (b.at.contains (e.getPosition()) && b.at.contains (e.getMouseDownPosition()) && b.unavailable.empty()) { choose (b.choice); return; }
}

bool LoudPanel::keyPressed (const juce::KeyPress& k)
{
    const int n = (int) buttons.size();
    const auto step = [&] (int by) { for (int i = 0; i < n; ++i) { focused = (focused + by + n) % n; if (buttons[(std::size_t) focused].unavailable.empty()) break; } repaint(); };
    if (k == juce::KeyPress (juce::KeyPress::escapeKey)) choose (Choice::cancel);
    else if (k == juce::KeyPress (juce::KeyPress::tabKey) || k == juce::KeyPress (juce::KeyPress::rightKey)) step (1);
    else if (k == juce::KeyPress (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier, 0) || k == juce::KeyPress (juce::KeyPress::leftKey)) step (-1);
    else if ((k == juce::KeyPress (juce::KeyPress::returnKey) || k == juce::KeyPress (juce::KeyPress::spaceKey)) && buttons[(std::size_t) focused].unavailable.empty()) choose (buttons[(std::size_t) focused].choice);
    return true;                                       // no key goes through it: neither a note nor Undo behind the question
}

std::unique_ptr<juce::AccessibilityHandler> LoudPanel::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
}

} // namespace sv::editor::gui
