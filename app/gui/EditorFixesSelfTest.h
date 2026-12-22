#pragma once
// D-57 (22 December 2026), workstream B: the app-level checks of the owner's sample-editor defects, run after the
// editor self-test by the same command:
//   SonicVault --editor-selftest OUTDIR --db FILE --peaks FILE [--select NAME]
// or alone:
//   SonicVault --editor-fixes-selftest OUTDIR --db FILE --peaks FILE [--select NAME]
// The real AppModel, EditorHost, controller, renderer and audio engine (simulated device); clicks are sent to the
// controls themselves. The source files' bytes are compared before and after (rule 1). Exit 0 when every check passes.
#include <functional>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class EditorFixesSelfTest
{
public:
    EditorFixesSelfTest (const juce::StringArray& args, std::function<void (int)> finish);
    ~EditorFixesSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
