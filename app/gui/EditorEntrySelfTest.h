#pragma once
// D-62, stream E (SV-BETA-002, Review 05 section 3): whose sound the DEVICE gets when a person goes from the lists into the sample editor and
// edits there, in the real main window, docked and in a window of its own.
//   SonicVault --editor-entry-selftest OUTDIR
// What the device was given is kept in OUTDIR/cap/<name>.f32 with a line in OUTDIR/captures.tsv; tests/dsp/width/measure_entry.py measures
// it again outside the app.
#include "SaveAndAddSelfTest.h"

namespace sv::gui {

class EditorEntrySelfTest
{
public:
    using MakeWindow = SaveAndAddSelfTest::MakeWindow;
    EditorEntrySelfTest (std::filesystem::path out, MakeWindow make, std::function<void (int exitCode)> done);
    ~EditorEntrySelfTest();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::gui
