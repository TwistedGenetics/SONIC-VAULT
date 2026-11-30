#include "LookAndFeel.h"

namespace sv::gui {

ModularLookAndFeel::ModularLookAndFeel()
{
    const auto& t = theme();
    setColourScheme ({ t.colour (C::base), t.colour (C::panel), t.colour (C::well), t.colour (C::line), t.colour (C::ink2),
                       t.colour (C::raised), t.colour (C::ink), t.colour (C::sel), t.colour (C::selInk) });
    setColour (juce::PopupMenu::backgroundColourId, t.colour (C::raised));
    setColour (juce::PopupMenu::textColourId, t.colour (C::ink));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.colour (C::sel));
    setColour (juce::PopupMenu::highlightedTextColourId, t.colour (C::selInk));
    setColour (juce::TextButton::buttonColourId, t.colour (C::raised));
    setColour (juce::TextButton::textColourOffId, t.colour (C::ink));
    setColour (juce::Label::textColourId, t.colour (C::ink));
    setColour (juce::ResizableWindow::backgroundColourId, t.colour (C::base));
    setColour (juce::DocumentWindow::textColourId, t.colour (C::ink));
    setColour (juce::AlertWindow::backgroundColourId, t.colour (C::panel));
    setColour (juce::AlertWindow::textColourId, t.colour (C::ink));
    setColour (juce::TooltipWindow::backgroundColourId, t.colour (C::raised));
    setColour (juce::TooltipWindow::textColourId, t.colour (C::ink));
    setColour (juce::ToggleButton::textColourId, t.colour (C::ink));
    setColour (juce::ToggleButton::tickColourId, t.colour (C::sel));
    setColour (juce::ListBox::backgroundColourId, t.colour (C::well));
    setColour (juce::ListBox::textColourId, t.colour (C::ink));
}

juce::Typeface::Ptr ModularLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    const auto& t = theme();
    const auto style = f.getTypefaceStyle();
    const Weight w = f.isBold() || style.containsIgnoreCase ("Bold") ? Weight::bold : style.containsIgnoreCase ("Medium") ? Weight::medium : Weight::regular;
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() || f.getTypefaceName().isEmpty())
        return t.fontPx (14, w).getTypefacePtr();
    return LookAndFeel_V4::getTypefaceForFont (f);
}

juce::Font ModularLookAndFeel::getComboBoxFont (juce::ComboBox&) { return theme().font (F::body); }
juce::Font ModularLookAndFeel::getPopupMenuFont() { return theme().font (F::body); }
juce::Font ModularLookAndFeel::getTextButtonFont (juce::TextButton&, int) { return theme().font (F::body, Weight::medium); }
juce::Font ModularLookAndFeel::getLabelFont (juce::Label&) { return theme().font (F::body); }

void ModularLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto& t = theme();
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (r, 6);
    g.setColour (box.hasKeyboardFocus (true) ? t.colour (C::focus) : t.colour (C::line));
    g.drawRoundedRectangle (r, 6, 1);
    juce::Path arrow;
    const float cx = (float) w - 16, cy = (float) h / 2;
    arrow.startNewSubPath (cx - 4, cy - 2); arrow.lineTo (cx, cy + 2); arrow.lineTo (cx + 4, cy - 2);
    g.setColour (t.colour (C::ink2));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void ModularLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const auto& t = theme();
    const float cy = (float) y + (float) h / 2;
    g.setColour (t.colour (C::raised));
    g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
    g.setColour (t.colour (C::sel));
    g.fillRoundedRectangle ((float) x, cy - 2, pos - (float) x, 4, 2);
    g.setColour (t.colour (C::ink));
    g.fillEllipse (pos - 6, cy - 6, 12, 12);
}

void ModularLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto& t = theme();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? t.colour (C::sel) : over ? t.colour (C::line) : t.colour (C::raised));
    g.fillRoundedRectangle (r, 7);
}

void ModularLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size, bool over, bool down)
{
    const auto& t = theme();
    // Proposed refinement V-3: the mockup shows no scroll bars; show the thumb only while the pointer is
    // over it or dragging (like macOS overlay scroll bars). Scrolling with the trackpad is unaffected.
    if (Theme::proposedRefinements() && ! over && ! down) return;
    auto thumb = vertical ? juce::Rectangle<float> ((float) x + 1, (float) start, (float) w - 2, (float) size)
                          : juce::Rectangle<float> ((float) start, (float) y + 1, (float) size, (float) h - 2);
    g.setColour (over ? t.colour (C::ink3) : t.colour (C::scrollThumb));
    g.fillRoundedRectangle (thumb, 3);
}

} // namespace sv::gui
