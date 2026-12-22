#pragma once
// The pack used by the failure-safety tests and by sv_export_abort_helper (a separate program, so it can be
// stopped in the middle of an export). No test macros here: the helper has none.
#include "ExportTestSupport.h"

#include <fstream>

namespace svtest::exp {

inline constexpr const char* safetyJobId = "0190c2a1-7e00-7000-8000-0000000000f5";
inline constexpr const char* safetyPackName = "Safety Pack";

struct SafetyPack
{
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;

    explicit SafetyPack (const fs::path& base, const std::string& name = safetyPackName)
    {
        lib = base / "library";
        out = base / "out";
        fs::create_directories (out);
        root = tree.add (name, {}, NodeKind::packProject);
        const auto drums = tree.add ("Drums", root);
        const auto bass = tree.add ("Bass", root);
        tree.addItem (drums, cat.add (makeOriginal (1, lib / "drums" / "kick.wav", svtest::sine (55, 0.8, 0.25, 44100), 44100, 1)));
        tree.addItem (drums, cat.add (makeOriginal (2, lib / "drums" / "snare.wav", svtest::noise (0.5, 0.2, 44100, 7), 44100, 1, 24)));
        tree.addItem (bass, cat.add (makeOriginal (3, lib / "bass" / "sub.wav", svtest::sine (41.2, 0.7, 0.5, 48000, 2), 48000, 2)));
        tree.addItem (root, cat.add (makeOriginal (4, lib / "pad.wav", svtest::sine (220, 0.4, 0.3, 44100), 44100, 1)));
    }
    sv::Result<ExportPlan> plan (ManifestPlacement manifest = ManifestPlacement::inside)
    {
        ExportSettings s;
        s.manifest = manifest;
        return planExport (tree, cat, root, s);
    }
    ExportRequest request (TargetKind kind) const
    {
        ExportRequest r;
        r.destinationParent = out;
        r.kind = kind;
        r.guard.libraryRoots = { lib };
        r.jobId = safetyJobId;
        r.createdAt = "2026-12-22T09:00:00.000Z";
        r.appVersion = "failure-safety";
        r.chunkBytes = 4096;
        return r;
    }
};

/** A previous export at the destination, which the person confirms for replacing: for a folder pack a folder with
 *  two files, for an archive a file, and (manifest beside) an older manifest beside it. Its bytes are fixed, so a
 *  test can tell it from the new export and check it byte for byte. */
inline void writePreviousExport (const fs::path& out, TargetKind kind, ManifestPlacement manifest)
{
    const fs::path target = out / (kind == TargetKind::zip ? std::string (safetyPackName) + ".zip" : std::string (safetyPackName));
    if (kind == TargetKind::zip) std::ofstream (target, std::ios::binary) << "the previous archive";
    else
    {
        fs::create_directories (target / "Old");
        std::ofstream (target / "Old" / "previous.wav", std::ios::binary) << "the previous export's sample";
        std::ofstream (target / manifestFileName, std::ios::binary) << "{\"previous\":true}";
    }
    if (manifest == ManifestPlacement::beside)
        std::ofstream (out / sv::utf8ToPath (besideManifestName (safetyPackName)), std::ios::binary) << "{\"previous\":\"beside\"}";
}

} // namespace svtest::exp
