#pragma once
// D-74 (Review 13, ruling 6): the Break view and Break Out in the real main window, used as a person uses them, with the app's own export service,
// catalogue and render store. Every control is reached with the mouse and with the keyboard, also on a small display; pictures of every state.
//   SonicVault --break-selftest OUTDIR          (a library of its own, made there; nothing else is read or written)
#include "SaveAndAddSelfTest.h"

namespace sv::gui {

class BreakSelfTest
{
public:
    BreakSelfTest (std::filesystem::path out, SaveAndAddSelfTest::MakeWindow make, std::function<void (int exitCode)> done);
    ~BreakSelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
