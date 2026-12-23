#pragma once
// Stream E (D-51): the app-level self-test of duplicates and Find Similar Sounds in the integrated app.
//   SonicVault --similarity-selftest OUTDIR --db FILE --peaks FILE
// Writes a small generated library into OUTDIR (before it is registered: generated sounds, never recordings),
// adds it through the app's model (the real scanner), lets the similarity service index it on its own thread,
// opens the inspector's Similar tab on a generated Reese bass and checks what it shows: the approved wording for
// duplicates (D-43), the near duplicates first among the closest matches, the second "Compare by" mode, a pair
// decision stored and withdrawn through the interface, and that no library file changed. Renders the tab to
// OUTDIR/similar-tab.png. Exit 0 when every check passes.
//
// SV-ENG-004: then the application's own main window, through the buttons of Review Duplicates and of the Similar tab:
// a pair of tracks, an offline copy with "Hide files that are offline" on and off, a library that is really disabled, and
// the lit tab when coming from each of the four.
#include <cstdint>
#include <functional>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace sv::gui {

class AppModel;
class DuplicateReviewWindow;

class SimilaritySelfTest
{
public:
    /** The application's main window as Main.cpp makes it (its class is private to that file), and what it showed. */
    struct MainWindowAccess
    {
        std::unique_ptr<juce::DocumentWindow> window;
        std::function<DuplicateReviewWindow* (std::int64_t sample)> review;   // Library > Review Duplicates, at a sample
        std::function<DuplicateReviewWindow*()> reviewWindow;                 // the same window, as it is
        std::function<void (std::int64_t sample)> showFromSimilarTab;         // the Similar tab's Show in Browser
        std::function<juce::StringArray()> notices;                          // the messages shown since the last call
        std::function<std::vector<std::int64_t>()> editors;                  // the samples of the open sample editors
        std::function<void (int tab)> clickTab, selectTab;                   // a click on a top-bar tab; a command that shows one
        std::function<int()> litTab;
        std::function<void()> commandE, doubleClick;                         // both open the editor on the selected row
    };
    using MakeMainWindow = std::function<MainWindowAccess (AppModel&, const juce::File& settings)>;
    SimilaritySelfTest (const juce::StringArray& args, MakeMainWindow makeWindow, std::function<void (int)> finish);
    ~SimilaritySelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
