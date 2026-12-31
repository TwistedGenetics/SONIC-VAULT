#pragma once
// The Peak and Output lines, the numbers behind "Details", and the question before a very loud sound (D-74; approved drawings: docs/design/d73-processing, D-75).
// They show what sv/editor/LoudnessText.h says and report what the person chose; they decide nothing. Every action can be reached by the keyboard.
#include "EditorGui.h"
#include "sv/editor/LoudnessText.h"
#include <functional>
#include <string>
#include <vector>

namespace sv::editor::gui {

/** One line of 36 px: the sign (drawn, not only a colour), 18 px bold text, and a button or a note at the right. */
class LoudLineView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LoudLineView (juce::String name);
    void setLine (const LoudLine&);
    const LoudLine& line() const { return shown; }
    /** The button was pressed, or the line where the line itself is the button. By mouse, Return or Space. */
    std::function<void()> onAction;
    bool hasAction() const { return ! shown.button.empty() || shown.details; }
    juce::Rectangle<float> buttonBounds() const;       // empty: no button is drawn
    /** The text and the button fit the width (for the checks). */
    bool fits() const;
    static constexpr int height = 36;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
private:
    LoudLine shown;
};

/** A box with rows of text and a row of buttons: the details (over the dock, nothing else blocked) or the question (over everything, which waits). */
class LoudPanel : public juce::Component
{
public:
    enum class Choice { cancel, playAnyway, fit };
    LoudPanel();
    void showDetails (const LoudDetails&, juce::Point<int> bottomLeft, bool canTurnDown);
    void showQuestion (const LoudQuestion&, bool offersFit);
    void close();
    bool showsQuestion() const { return isVisible() && question; }
    bool showsDetails() const { return isVisible() && ! question; }
    /** Called once for each time it was shown; the panel is closed by then. Details: cancel is Close. */
    std::function<void (bool wasQuestion, Choice)> onChoice;

    juce::Rectangle<int> boxBounds() const { return box; }
    juce::Rectangle<int> buttonBounds (Choice) const;  // empty: not offered
    juce::String wording() const;                      // all of its text
    void paint (juce::Graphics&) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void inputAttemptWhenModal() override {}
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
private:
    struct Line { std::string left, text; float px = 16, height = 22, gap = 0; Weight weight = Weight::regular; bool dim = false; };
    struct Button { Choice choice; std::string text; bool primary = false; std::string unavailable; juce::Rectangle<int> at; };
    void layout();
    void choose (Choice);
    bool question = false;
    std::string title;
    std::vector<Line> lines;
    std::vector<Button> buttons;
    int focused = 0;
    juce::Point<int> anchor;
    juce::Rectangle<int> box;
};

} // namespace sv::editor::gui
