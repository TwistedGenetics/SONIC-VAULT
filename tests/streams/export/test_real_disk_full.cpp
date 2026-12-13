// Disk full on a real volume (Review 02, F-7; lead's item 4), beside the injected disk-full tests in
// test_folder_export.cpp and test_zip_export.cpp. The test fills a real small volume:
// - SV_TEST_SMALL_VOLUME, when set: a mounted volume of a few MB that the test may fill (in the Linux
//   sandbox: mount -t tmpfs -o size=4m tmpfs <dir>);
// - otherwise on macOS: a 20 MB disk image made and attached with hdiutil (tests/unit/DiskImages.h);
// - otherwise the test is skipped with that reason, never passed.
#include "ExportTestSupport.h"
#if defined(__APPLE__)
#include "DiskImages.h"
#endif

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <fstream>

using namespace svtest::exp;

namespace {

/** Appends to `file` until the volume refuses more, or `limit` bytes; returns the bytes written. A stream
 *  (not fopen) so the path works on every platform; each chunk is flushed so a full volume shows at once. */
std::uint64_t fill (const fs::path& file, std::uint64_t limit = ~std::uint64_t (0))
{
    std::ofstream out (file, std::ios::binary | std::ios::app);
    if (! out) return 0;
    const std::vector<char> chunk (64 * 1024, 'x');
    std::uint64_t n = 0;
    while (n < limit && out)
    {
        const auto want = (std::streamsize) std::min<std::uint64_t> (chunk.size(), limit - n);
        if (! out.write (chunk.data(), want) || ! out.flush()) break;   // the volume is full
        n += (std::uint64_t) want;
    }
    return n;
}

} // namespace

TEST_CASE ("disk full on a real volume: refused by the pre-flight, or failed cleanly while writing", "[export][faults][real-volume]")
{
    svtest::TempDir tmp;
    fs::path volume;
#if defined(__APPLE__)
    std::unique_ptr<svtest::DiskImage> image;
#endif
    if (const char* v = std::getenv ("SV_TEST_SMALL_VOLUME"); v != nullptr && *v != '\0')
        volume = v;
    else
    {
#if defined(__APPLE__)
        image = std::make_unique<svtest::DiskImage> (tmp.path, "HFS+", "SVExportFull");
        image->attach (tmp.path / "volume");
        volume = tmp.path / "volume";
#else
        SKIP ("no small real volume: set SV_TEST_SMALL_VOLUME to a mounted volume of a few MB that the test may fill "
              "(Linux: mount -t tmpfs -o size=4m tmpfs <dir>); the injected disk-full tests still ran");
#endif
    }
    REQUIRE (fs::is_directory (volume));
    REQUIRE (fs::space (volume).capacity <= (64ull << 20));   // a small volume only: the test fills it
    INFO ("volume: " << sv::pathToUtf8 (volume) << ", capacity " << fs::space (volume).capacity << " bytes");

    // Sources on the temporary folder's own volume; the destination and the filler on the small one.
    const auto lib = tmp.path / "library";
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Full Pack", {}, NodeKind::packProject);
    for (int i = 1; i <= 4; ++i)
        tree.addItem (root, cat.add (makeOriginal (i, lib / ("tone " + std::to_string (i) + ".wav"),
                                                   svtest::sine (100.0 * i, 0.5, 0.5, 44100, 2), 44100, 2, 24)));
    const auto before = snapshot (lib);
    ExportSettings s;
    s.pack.name = "Full Pack";
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    REQUIRE_FALSE (plan->hasErrors());
    const auto dest = volume / ("sv-export-full-" + sv::newUuid());
    const auto filler = volume / ("sv-filler-" + sv::newUuid());
    fs::create_directories (dest);
    auto request = [&]
    {
        ExportRequest r;
        r.destinationParent = dest;
        r.guard.libraryRoots = { lib };
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-02T12:00:00.000Z";
        return r;
    };

    SECTION ("too little free space: the pre-flight refuses it, from the volume's real free space")
    {
        const auto filled = fill (filler);
        REQUIRE (filled > 0);
        // Free about half of what the export needs.
        fs::resize_file (filler, filled - std::min<std::uint64_t> (filled, plan->estimatedBytes / 2));
        auto fsys = makeRealExportFs();
        CopyItemSource src (*fsys);
        const auto rep = runExport (*plan, request(), *fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::notEnoughSpace);
        CHECK (listNames (dest).empty());
    }
    SECTION ("the volume fills while writing: disk_full, and nothing is left at the destination")
    {
        Faults faults;   // no injected fault: only a hook that fills the real volume as the second item starts
        int files = 0;
        bool filled = false;
        faults.onCreateFile = [&] (const fs::path& p)
        {
            if (sv::pathToUtf8 (p.filename()) != stagingMarkerName && ++files == 2) filled = fill (filler) > 0;
        };
        FaultFs fsys (faults);
        CopyItemSource src (fsys);
        const auto rep = runExport (*plan, request(), fsys, src);
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        CHECK (filled);
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::diskFull);
        CHECK (rep.count (ItemState::done) == 0);
        CHECK (rep.leftover.empty());
        CHECK (listNames (dest).empty());   // no target and no staging folder, on a full volume
    }
    std::error_code ec;
    fs::remove (filler, ec);
    fs::remove_all (dest, ec);
    CHECK (snapshot (lib) == before);
}
