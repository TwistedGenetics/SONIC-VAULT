// sv_export_abort_helper: runs one export and ends the process, without any clean-up, at a chosen moment (a crash
// or a power cut in the middle of writing). Used by test_failure_safety.cpp and test_export_transaction.cpp.
//   sv_export_abort_helper <base folder> <folder|zip> <inside|beside> <fresh|replace> <when> <N>
//     when: none            the export runs to its end
//           create          the process ends when the export creates its N-th file (before it exists)
//           rename-before   ... just before the export's N-th rename
//           rename-after    ... just after the export's N-th rename
//     replace: a previous export (PreviousExport in FailureSafetyFixture.h) is put at the destination first, and
//              the export replaces it with the person's confirmation.
// Writes "creates <count> renames <count>" to <base>/counts.txt when the export ran to its end.
// Exit: 42 when it ended itself, 0 when the export completed, 1 for anything else.
#include "FailureSafetyFixture.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace svtest::exp;

int main (int argc, char** argv)
{
    if (argc != 7) { std::fprintf (stderr, "usage: sv_export_abort_helper <base> <folder|zip> <inside|beside> <fresh|replace> <none|create|rename-before|rename-after> <N>\n"); return 1; }
    const fs::path base = sv::utf8ToPath (argv[1]);
    const TargetKind kind = std::string (argv[2]) == "zip" ? TargetKind::zip : TargetKind::folder;
    const auto manifest = std::string (argv[3]) == "beside" ? ManifestPlacement::beside : ManifestPlacement::inside;
    const bool replace = std::string (argv[4]) == "replace";
    const std::string when = argv[5];
    const int at = std::atoi (argv[6]);
    SafetyPack pack (base);
    auto plan = pack.plan (manifest);
    if (! plan || plan->hasErrors()) return 1;
    if (replace) writePreviousExport (pack.out, kind, manifest);
    int creates = 0;
    Faults faults;
    faults.refuseWhileOpen = false;
    // No destructors, no flush, no clean-up: as a crash leaves things.
    faults.onCreateFile = [&] (const fs::path&) { if (++creates == at && when == "create") std::_Exit (42); };
    faults.onRename = [&] (int number, const fs::path&, const fs::path&, bool after)
    {
        if (number == at && ((when == "rename-before" && ! after) || (when == "rename-after" && after))) std::_Exit (42);
    };
    FaultFs fsys (faults);
    CopyItemSource src (fsys);
    auto req = pack.request (kind);
    if (replace)
    {
        const auto pf = preflight (*plan, pack.out, kind, req.guard, fsys);
        if (pf.status.code != errc::destinationExists) return 1;
        req.replace = confirmReplace (pf);
    }
    const auto rep = runExport (*plan, req, fsys, src);
    { std::ofstream count (base / "counts.txt"); count << "creates " << creates << " renames " << fsys.renames() << "\n"; }
    return rep.state == JobState::completed ? 0 : 1;
}
