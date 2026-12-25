#pragma once
// D-63, stream I: whether an edit is saved is read from the library at that moment (Review 06, the blocker). The real main window and its
// editors, used with the mouse. "At once" is one message: the editors' half-second look cannot run in between.
//   SonicVault --saved-state-selftest OUTDIR
#include "SaveAndAddSelfTest.h"

namespace sv::gui {

class SavedStateSelfTest
{
public:
    using MakeWindow = SaveAndAddSelfTest::MakeWindow;
    SavedStateSelfTest (std::filesystem::path out, MakeWindow make, std::function<void (int exitCode)> done);
    ~SavedStateSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
