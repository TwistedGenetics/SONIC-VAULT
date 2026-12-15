#pragma once
// Stream E (D-51): the app-level self-test of duplicates and Find Similar Sounds in the integrated app.
//   SonicVault --similarity-selftest OUTDIR --db FILE --peaks FILE
// Writes a small generated library into OUTDIR (before it is registered: generated sounds, never recordings),
// adds it through the app's model (the real scanner), lets the similarity service index it on its own thread,
// opens the inspector's Similar tab on a generated Reese bass and checks what it shows: the approved wording for
// duplicates (D-43), the near duplicates first among the closest matches, the second "Compare by" mode, a pair
// decision stored and withdrawn through the interface, and that no library file changed. Renders the tab to
// OUTDIR/similar-tab.png. Exit 0 when every check passes.
#include <functional>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class SimilaritySelfTest
{
public:
    SimilaritySelfTest (const juce::StringArray& args, std::function<void (int)> finish);
    ~SimilaritySelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
