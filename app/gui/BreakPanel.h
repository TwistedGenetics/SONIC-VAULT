#pragma once
// The Break view of the sample editor (D-74; approved drawings D-75: docs/design/d73-break-workflow, pictures 1 and 2), over the whole editor
// beside the Edit view, which is not changed. It draws breaks::BreakView and hands every press and key to it; the edits, the Undo and the sound
// are the editor's (EditorHost). Break Out opens BreakOutSheet over it. Message thread only.
#include "BreakControls.h"
#include "sv/breaks/BreakView.h"
#include <memory>

namespace sv::gui {

class BreakOutSheet;

/** The selected part with the grid over it and the slices' numbers below. */
class BreakWave final : public juce::Component
{
public:
    BreakWave() { setInterceptsMouseClicks (false, false); }
    void setSource (std::shared_ptr<const render::SourcePcm>, std::shared_ptr<const waveform::Levels>);
    void show (const breaks::BreakView&);
    void paint (juce::Graphics&) override;
    void resized() override { columns.clear(); }
private:
    void measure();
    editor::gui::WaveformView probe;                            // reads the lowest and highest sample under a column, as the Edit view does
    std::shared_ptr<const render::SourcePcm> pcm;
    breaks::SourceRegion part;
    std::vector<breaks::GridLine> beats;
    std::vector<std::int64_t> starts;                           // the slices', the first at the part's start
    std::vector<std::pair<float, float>> columns;
};

class BreakPanel final : public juce::Component, private juce::Timer
{
public:
    BreakPanel (breaks::BreakView&, editor::EditSession&, std::shared_ptr<const render::SourcePcm>, std::shared_ptr<const waveform::Levels>);
    ~BreakPanel() override;

    std::function<void()> onEdited;                             // the session was changed from here
    std::function<void()> onShowEdit, onClose, onPlay;          // onPlay: also Stop
    std::function<bool()> playing;
    std::function<std::unique_ptr<BreakOutSheet> (std::string& why)> makeSheet;

    /** Everything shown again from the view. */
    void update();
    breaks::BreakView& view() { return state; }
    BreakOutSheet* sheet() { return over.get(); }
    void closeSheet();
    bool openSheet();
    /** Before Undo, Edit or Close at the top: an open question is put away first. False: files are being written now. */
    bool leaveSheet();
    void say (std::string what) { message = std::move (what); repaint(); }
    const std::string& said() const { return message; }         // at the foot, when something was refused
    juce::Component& part (breaks::BreakView::Part);
    juce::Rectangle<int> choiceBounds (breaks::BreakView::Part, int option);
    /** Every control a person can press now, with its name. */
    std::vector<std::pair<std::string, juce::Component*>> controls();
    void focusFirst();
    /** The height of the part of the display that windows can use, in the app's units (0: not known). On a small display the smallest window goes on
        under the Dock and cannot be moved higher: then the view keeps to the part that can be seen. Self-tests replace it. */
    static std::function<int()> displayHeight;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }

private:
    struct Keys final : juce::KeyListener
    {
        explicit Keys (BreakPanel& p) : panel (p) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component* c) override { return panel.takeKey (k, *c); }
        using juce::KeyListener::keyPressed;
        BreakPanel& panel;
    };
    void timerCallback() override;
    bool takeKey (const juce::KeyPress&, juce::Component&);
    void press (breaks::BreakView::Part, breaks::BreakView::Key = breaks::BreakView::Key::press);
    void did (breaks::BreakView::Action);
    void done (bool ok);
    void commitBars();
    void commitTarget();
    void listProjects();
    std::size_t stamp() const;
    int seenHeight() const;
    int laidOutFor = 0;

    breaks::BreakView& state;
    editor::EditSession& session;
    Keys keys { *this };
    breakui::Metrics m;
    std::string message;
    std::size_t shown = 0;
    bool updating = false, playingShown = false;
    breakui::Choices views { { "Edit", "Break" }, "View" }, slices { { "Hits", "1/8", "1/16" }, "Slices" }, source { { "Typed", "Project" }, "Target tempo from" };
    breakui::Button undo, close, less, more, project { breakui::Button::Look::field }, play, breakOut { breakui::Button::Look::primary };
    breakui::Field bars { "Number of bars", true }, target { "Target tempo in BPM", false };
    BreakWave wave;
    juce::Rectangle<int> line, cards[3], foot;
    std::unique_ptr<BreakOutSheet> over;
};

} // namespace sv::gui
