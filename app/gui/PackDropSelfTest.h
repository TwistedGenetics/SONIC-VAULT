#pragma once
// D-59 sections 3 and 6, D-61: the pack's name in the export window, and folders dropped from Finder on Libraries, used as
// a person uses them: real mouse, key and file-drag events given to the window. Pictures at three window sizes, at the
// interface sizes 100 % and 150 %.
//   SonicVault --pack-drop-selftest OUT --db FILE --peaks FILE       (a showcase copy; its files are only read)
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

namespace sv::gui {

class PackDropSelfTest
{
public:
    PackDropSelfTest (const juce::StringArray& args, std::function<void (int)> finished);
    ~PackDropSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
