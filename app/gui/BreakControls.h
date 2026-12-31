#pragma once
// The controls of the Break view and the Break Out screen (D-74, approved drawings D-75, docs/design/d73-break-workflow/look.css): sizes,
// buttons, choices and text fields that take the keyboard and say what they are to a screen reader. Message thread only.
#include "EditorGui.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <string>
#include <vector>

namespace sv::gui::breakui {

using EdTheme = editor::gui::Theme;
using EdWeight = editor::gui::Weight;

/** look.css: from 1500 px width on everything is larger. No text is under 16 px. */
struct Metrics
{
    float body = 17, head = 19, big = 34;
    int ctl = 40, pad = 14;
    static Metrics of (int width) { return width >= 1500 ? Metrics { 20, 23, 46, 50, 22 } : Metrics {}; }
    float line() const { return std::round (body * 1.3f); }
};
constexpr int topHeight = 64, topControl = 42;
constexpr float topText = 17, tagText = 16;

struct Tones { juce::Colour bg, border, ink; };
inline Tones warn() { return { theme().colour (C::warnBg), theme().colour (C::warnBorder), theme().colour (C::warnInk) }; }
inline Tones safe() { return { theme().colour (C::safeBg), theme().colour (C::safeBorder), theme().colour (C::safeInk) }; }
inline Tones danger() { return { theme().colour (C::dangerBg), theme().colour (C::dangerBorder), theme().colour (C::dangerInk) }; }

inline juce::String u (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

/** Words after one another on one line, each with its own weight and colour; what does not fit ends in dots. Returns where it ends. */
struct Words { std::string text; EdWeight weight; juce::Colour colour; };
float drawWords (juce::Graphics&, const std::vector<Words>&, juce::Rectangle<float> box, float px);
/** The same, broken into lines. Returns the height; draws nothing without `g`. */
float wrapWords (juce::Graphics* g, const std::vector<Words>&, float x, float y, float width, float px);
/** The app's mark. */
void paintMark (juce::Graphics&, juce::Rectangle<float>, juce::Colour);
void drawTag (juce::Graphics&, const std::string&, juce::Rectangle<float>, Tones);
inline float tagWidth (const std::string& s) { return editor::gui::measureText (s, tagText, EdWeight::bold) + 26; }

class Button final : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Look { normal, primary, field };                 // field: a value with a list behind it
    explicit Button (Look l = Look::normal) : look (l) { setWantsKeyboardFocus (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void setText (std::string t, std::string spoken = {});
    const std::string& text() const { return words; }
    void setTextSize (float px) { size = px; repaint(); }
    void setLook (Look l) { look = l; repaint(); }
    /** Dimmed. It can still be pressed: then `onPress` says why nothing happens. */
    void setAvailable (bool a) { if (available != a) { available = a; repaint(); } }
    bool isAvailable() const { return available; }
    int wanted (int pad = 16) const { return (int) std::ceil (editor::gui::measureText (words, size, look == Look::primary ? EdWeight::bold : EdWeight::semibold)) + 2 * pad + 2; }
    std::function<void()> onPress;
    void press() { if (onPress) { auto f = onPress; f(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() || getLocalBounds().contains (e.getPosition())) press(); }
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
private:
    Look look;
    std::string words;
    float size = 17;
    bool available = true;
};

class Choices final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Choices (std::vector<std::string> o, std::string what) : options (std::move (o)), name (std::move (what)), open (options.size(), true) { setWantsKeyboardFocus (true); setChosen (-1); }
    void setChosen (int i);
    int chosen() const { return at; }
    void setAvailable (int i, bool a) { if (open[(std::size_t) i] != a) { open[(std::size_t) i] = a; repaint(); } }
    void setTextSize (float px) { size = px; repaint(); }
    int wanted() const;
    juce::Rectangle<float> bounds (int i) const;                // one option, for clicks and tests
    std::function<void (int)> onChoose;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group); }
private:
    std::vector<std::string> options;
    std::string name;
    std::vector<bool> open;
    int at = -1;
    float size = 17;
};

/** A field to type in, as drawn: a dark well with a line that is green and thick where a value is wanted. */
class Field final : public juce::TextEditor
{
public:
    Field (const std::string& what, bool centred);
    void setTextSize (float px);
    void paintOverChildren (juce::Graphics&) override;
    void focusLost (FocusChangeType c) override { juce::TextEditor::focusLost (c); setHighlightedRegion ({}); }
};

/** The line around the control that has the keyboard; for a panel's paintOverChildren. */
void paintFocus (juce::Graphics&, juce::Component& panel);

} // namespace sv::gui::breakui
