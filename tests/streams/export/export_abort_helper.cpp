// sv_export_abort_helper: runs one export and ends the process, without any clean-up, when the export creates its
// N-th file (a crash or a power cut in the middle of writing). Used by test_failure_safety.cpp.
//   sv_export_abort_helper <base folder> <folder|zip> <inside|beside> <N>      N = 0: never; the export completes
// Writes "creates <count>" to <base>/creates.txt when the export ran to its end. Exit: 42 when it ended itself at the N-th file,
// 0 when the export completed, 1 for anything else.
#include "FailureSafetyFixture.h"

#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <string>

using namespace svtest::exp;

int main (int argc, char** argv)
{
    if (argc != 5) { std::fprintf (stderr, "usage: sv_export_abort_helper <base> <folder|zip> <inside|beside> <N>\n"); return 1; }
    const fs::path base = sv::utf8ToPath (argv[1]);
    const TargetKind kind = std::string (argv[2]) == "zip" ? TargetKind::zip : TargetKind::folder;
    const auto manifest = std::string (argv[3]) == "beside" ? ManifestPlacement::beside : ManifestPlacement::inside;
    const int abortAt = std::atoi (argv[4]);
    SafetyPack pack (base);
    auto plan = pack.plan (manifest);
    if (! plan || plan->hasErrors()) return 1;
    int creates = 0;
    Faults faults;
    faults.refuseWhileOpen = false;
    faults.onCreateFile = [&] (const fs::path&)
    {
        if (++creates == abortAt) std::_Exit (42);   // no destructors, no flush, no clean-up: as a crash leaves things
    };
    FaultFs fsys (faults);
    CopyItemSource src (fsys);
    const auto rep = runExport (*plan, pack.request (kind), fsys, src);
    { std::ofstream count (base / "creates.txt"); count << "creates " << creates << "\n"; }
    return rep.state == JobState::completed ? 0 : 1;
}
