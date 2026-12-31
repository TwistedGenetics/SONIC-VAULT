#pragma once
// D-74 (Review 13, ruling 7; the owner's decisions D-75, 1 to 8): the filter's controls, the Peak and Output lines, the question before a very loud sound on every
// way of starting one, and Turn Down to Fit, in the app itself:
//   SonicVault --loudness-selftest OUTDIR --db FILE --peaks FILE [--select NAME]
// The real AppModel, EditorHost, MainComponent, renderer and audio engine (simulated device). Clicks go to the controls, after a check that the mouse reaches them on
// this display. The source files' bytes are compared before and after. Pictures of every state are written. Exit 0 when every check passes.
#include <functional>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class LoudnessSelfTest
{
public:
    LoudnessSelfTest (const juce::StringArray& args, std::function<void (int)> finish);
    ~LoudnessSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
