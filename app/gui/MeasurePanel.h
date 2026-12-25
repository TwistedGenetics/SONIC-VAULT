#pragma once
// Progress of Analyse Selected Samples and of Library > Measure Suggestions (D-57 section 5): how far, Cancel, and at
// the end what was measured and which files were left out, by name. At the bottom right, over the browser; the rest of
// the window stays usable. It only reads AppModel::measuring(); the work runs on the scanner's threads.
#include "AppModel.h"
#include "Organisation.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class MeasurePanel final : public juce::Component, private juce::Timer
{
public:
    explicit MeasurePanel (AppModel& model);
    void paint (juce::Graphics&) override;
    void resized() override;
    /** Where it goes in the window's content area. */
    void place (juce::Rectangle<int> area);
    /** Reads the state now (the timer does it ten times a second). */
    void update();
    OrgButton& button() { return action; }           // Cancel, then Close
    juce::String text() const;
private:
    void timerCallback() override { update(); }
    AppModel& model;
    AppModel::Measuring now;
    std::uint64_t closed = 0;                        // the run whose result was closed
    juce::Rectangle<int> area;
    OrgButton action { "Cancel" };
};

} // namespace sv::gui
