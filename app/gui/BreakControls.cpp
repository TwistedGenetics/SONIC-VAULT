#include "BreakControls.h"

namespace sv::gui::breakui {

using editor::gui::drawText;
using editor::gui::measureText;

float drawWords (juce::Graphics& g, const std::vector<Words>& all, juce::Rectangle<float> box, float px)
{
    float x = box.getX();
    for (const auto& w : all)
    {
        if (w.text.empty() || x >= box.getRight()) continue;
        const float wide = measureText (w.text, px, w.weight);
        g.setColour (w.colour);
        g.setFont (EdTheme::font (px, w.weight));
        g.drawText (u (w.text), juce::Rectangle<float> (x, box.getY(), std::min (wide + 1, box.getRight() - x), box.getHeight()), juce::Justification::centredLeft, true);
        x += wide;
    }
    return std::min (x, box.getRight());
}

float wrapWords (juce::Graphics* g, const std::vector<Words>& all, float x, float y, float width, float px)
{
    juce::AttributedString a;
    for (const auto& w : all) a.append (u (w.text), EdTheme::font (px, w.weight), w.colour);
    a.setWordWrap (juce::AttributedString::byWord);
    const float line = px * 1.3f, between = juce::jmax (0.f, line - EdTheme::font (px).getHeight());      // CSS line-height 1.3
    a.setLineSpacing (between);
    juce::TextLayout t;
    t.createLayout (a, width);
    const float high = line * (float) std::max (1, t.getNumLines());
    if (g != nullptr) t.draw (*g, { x, y + between / 2, width, high });
    return high;
}

void paintMark (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)     // as the Edit view's (EditorWindowA.cpp, markIcon)
{
    const float k = r.getWidth() / 32.f;
    const auto at = [&] (float x, float y) { return juce::Point<float> (r.getX() + x * k, r.getY() + y * k); };
    juce::Path w, t;
    w.startNewSubPath (at (1, 10)); w.cubicTo (at (6, 0), at (10, 0), at (16, 10)); w.cubicTo (at (22, 20), at (26, 20), at (31, 10));
    w.startNewSubPath (at (1, 10)); w.cubicTo (at (6, 20), at (10, 20), at (16, 10)); w.cubicTo (at (22, 0), at (26, 0), at (31, 10));
    for (const auto& [x, a, b] : { std::tuple { 6.f, 4.6f, 15.4f }, { 11.f, 3.4f, 16.6f }, { 21.f, 3.4f, 16.6f }, { 26.f, 4.6f, 15.4f } }) { t.startNewSubPath (at (x, a)); t.lineTo (at (x, b)); }
    g.setColour (c);
    g.strokePath (w, juce::PathStrokeType (2.4f * k));
    g.strokePath (t, juce::PathStrokeType (1.4f * k));
}

void drawTag (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, Tones t)
{
    g.setColour (t.bg);
    g.fillRoundedRectangle (r, 14);
    g.setColour (t.border);
    g.drawRoundedRectangle (r.reduced (0.5f), 13.5f, 1);
    drawText (g, s, r, tagText, EdWeight::bold, t.ink, juce::Justification::centred);
}

// ---- button
void Button::setText (std::string t, std::string spoken)
{
    setTitle (u (spoken.empty() ? t : spoken));
    if (words != t) { words = std::move (t); repaint(); }
}

void Button::paint (juce::Graphics& g)
{
    const auto& C = EdTheme::colours();
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool primary = look == Look::primary && available;
    g.setColour (! available ? juce::Colours::transparentBlack : primary ? C.sel : look == Look::field ? C.well : C.raised);
    g.fillRoundedRectangle (r, 8);
    if (isMouseOver (true) && available) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r, 8); }
    g.setColour (primary ? C.sel : C.line);
    if (available) g.drawRoundedRectangle (r, 8, 1);
    else
    {
        juce::Path p, dashed;
        p.addRoundedRectangle (r, 8);
        const float dash[] = { 5, 4 };
        juce::PathStrokeType (1).createDashedStroke (dashed, p, dash, 2);
        g.fillPath (dashed);
    }
    drawText (g, words, getLocalBounds().toFloat().reduced (look == Look::field ? 13 : 4, 0), size, primary ? EdWeight::bold : EdWeight::semibold, primary ? C.selInk : available ? C.ink : C.ink2,
              look == Look::field ? juce::Justification::centredLeft : juce::Justification::centred);
}

bool Button::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress (juce::KeyPress::returnKey) && k != juce::KeyPress (juce::KeyPress::spaceKey)) return false;
    press();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> Button::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { press(); }));
}

// ---- choices
void Choices::setChosen (int i)
{
    setTitle (u (name + (i >= 0 ? ": " + options[(std::size_t) i] : ": none")));
    if (at != i) { at = i; repaint(); }
}

int Choices::wanted() const
{
    float w = 8;
    for (const auto& o : options) w += measureText (o, size, EdWeight::bold) + 26;
    return (int) std::ceil (w);
}

juce::Rectangle<float> Choices::bounds (int i) const
{
    float x = 4;
    for (int k = 0; k < i; ++k) x += measureText (options[(std::size_t) k], size, EdWeight::bold) + 26;
    return { x, 4, measureText (options[(std::size_t) i], size, EdWeight::bold) + 26, (float) getHeight() - 8 };
}

void Choices::paint (juce::Graphics& g)
{
    const auto& C = EdTheme::colours();
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (C.well);
    g.fillRoundedRectangle (r, 8);
    g.setColour (C.line);
    g.drawRoundedRectangle (r, 8, 1);
    for (int i = 0; i < (int) options.size(); ++i)
    {
        const auto b = bounds (i);
        if (i == at) { g.setColour (C.sel); g.fillRoundedRectangle (b, 6); }
        drawText (g, options[(std::size_t) i], b, size, i == at ? EdWeight::bold : EdWeight::semibold, i == at ? C.selInk : open[(std::size_t) i] ? C.ink2 : C.ink3, juce::Justification::centred);
    }
}

void Choices::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) options.size(); ++i)
        if (bounds (i).expanded (0, 4).contains (e.position) && onChoose) { auto f = onChoose; f (i); return; }
}

// ---- field
Field::Field (const std::string& what, bool centred)
{
    const auto& C = EdTheme::colours();
    setTitle (u (what));
    setMultiLine (false);
    setSelectAllWhenFocused (true);
    setTabKeyUsedAsCharacter (false);
    setJustification (centred ? juce::Justification::centred : juce::Justification::centredLeft);
    setBorder ({});
    setIndents (centred ? 0 : 12, 0);
    setColour (backgroundColourId, C.well);
    setColour (outlineColourId, juce::Colours::transparentBlack);
    setColour (focusedOutlineColourId, juce::Colours::transparentBlack);
    setColour (textColourId, C.ink);
    setColour (highlightColourId, C.sel);
    setColour (highlightedTextColourId, C.selInk);
    setColour (juce::CaretComponent::caretColourId, C.ink);
}

void Field::setTextSize (float px)
{
    setFont (EdTheme::font (px, EdWeight::bold));
    applyFontToAllText (EdTheme::font (px, EdWeight::bold));
}

void Field::paintOverChildren (juce::Graphics& g)
{
    g.setColour (EdTheme::colours().sel);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 7, 2);
}

void paintFocus (juce::Graphics& g, juce::Component& panel)
{
    auto* c = juce::Component::getCurrentlyFocusedComponent();
    if (c == nullptr || c == &panel || ! panel.isParentOf (c)) return;
    g.setColour (EdTheme::colours().ink);
    g.drawRoundedRectangle (panel.getLocalArea (c, c->getLocalBounds()).toFloat().expanded (3.5f), 10, 2);
}

} // namespace sv::gui::breakui
