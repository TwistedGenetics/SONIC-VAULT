#pragma once
// The Break Out screen (D-74; approved drawings D-75, pictures 3 and 4), over the Break view. It draws breaks::BreakOutQuestion; the files are
// written on a worker by the app's export service (breaks::prepareBreakOut, runBreakOut). Not drawn in the pictures, in the same style: the
// progress with Stop, and the result. Message thread only.
#include "BreakControls.h"
#include "ExportSheets.h"
#include "sv/breaks/BreakOutQuestion.h"

namespace sv::gui {

class BreakOutSheet final : public juce::Component, private juce::Timer
{
public:
    /** `request`: the slices, the tempo and the original; place and name are asked here. */
    BreakOutSheet (ExportHost&, breaks::BreakOutQuestion::Facts, breaks::BreakOutRequest request, std::vector<std::filesystem::path> libraryRoots);
    ~BreakOutSheet() override;                                  // stops a job that runs; nothing of it stays

    std::function<void()> onDone;                               // Cancel or Done
    std::function<void (std::function<void (std::filesystem::path)>)> askFolder;       // the system's window; replaced by tests
    std::function<void (const std::filesystem::path&)> reveal;

    breaks::BreakOutQuestion& question() { return state; }
    bool isWriting() const { return page == Page::writing; }
    bool isFinished() const { return page == Page::written; }
    const breaks::BreakOutResult& result() const { return outcome; }
    const std::filesystem::path& writtenTo() const { return folder; }
    void setFolder (const std::filesystem::path&);
    void focusFirst();
    std::vector<std::pair<std::string, juce::Component*>> controls();
    breakui::Field& nameField() { return name; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics& g) override { breakui::paintFocus (g, *this); }
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }

private:
    enum class Page { asking, writing, written, failed };
    struct Keys final : juce::KeyListener
    {
        explicit Keys (BreakOutSheet& s) : sheet (s) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component* c) override { return sheet.takeKey (k, *c); }
        using juce::KeyListener::keyPressed;
        BreakOutSheet& sheet;
    };
    bool takeKey (const juce::KeyPress&, juce::Component&);
    void timerCallback() override;
    void update();
    void did (breaks::BreakOutQuestion::Action);
    void pressPrimary();
    void write();
    void finished (std::shared_ptr<Result<exp::ExportOutcome>>);
    void chooseFolder();
    std::pair<std::vector<breakui::Words>, std::optional<breakui::Tones>> note() const;

    ExportHost& host;
    breaks::BreakOutQuestion state;
    breaks::BreakOutRequest request;
    Keys keys { *this };
    breakui::Metrics m;
    Page page = Page::asking;
    breaks::BreakOutResult outcome;
    std::filesystem::path folder;
    std::shared_ptr<contracts::CancelToken> token;
    std::shared_ptr<exp::ExportProgress> progress;
    breakui::Button choose, cancel, primary { breakui::Button::Look::primary };
    breakui::Field name { "Name of the new folder", false };
    juce::Rectangle<int> sheet, left, right, place, foot;
    int nameLabelY = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    static std::filesystem::path lastFolder;                    // for the next Break Out until the app quits
};

} // namespace sv::gui
