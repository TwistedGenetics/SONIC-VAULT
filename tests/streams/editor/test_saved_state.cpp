// Whether an edit is in the library (D-63; Review 06, the blocker): read from the library, compared by identity, recipe and slice markers.
#include "EditorTestSupport.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/editor/SaveAndAdd.h"
#include "sv/editor/SavedState.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/VirtualSamples.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdio>

using namespace sv::editor;
namespace vt = sv::virt;
using State = InLibrary::State;

namespace {
struct Lib
{
    svtest::TempDir tmp;
    std::unique_ptr<sv::db::Database> db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
    vt::Organiser org { *db };
    std::string uuid = "9d4b1e2c-0f6a-5b7d-8c9e-1a2b3c4d5e6f";
    vt::NodeId folder;
    Lib()
    {
        db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
                  "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
                  "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
                  "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                  "  VALUES (7, '" + uuid + "', 1, 1, 'Amen_170.wav', 'Amen_170.wav', 'wav', 10, 1, 'now', 'now');");
        vt::NewNode g; g.kind = vt::NodeKind::group; g.name = "Next Track";
        auto divider = org.create (g);
        REQUIRE (divider.ok());
        vt::NewNode f; f.kind = vt::NodeKind::folder; f.name = "Breaks"; f.parent = *divider;
        auto made = org.create (f);
        REQUIRE (made.ok());
        folder = *made;
    }
    sv::recipe::Recipe recipe (int semitones) const
    {
        auto r = sv::recipe::makeNeutral ({ uuid, "xxh3-128:00112233445566778899aabbccddeeff", 44100, 2, 44100 });
        r.pitch.transposeSemitones = semitones;
        return r;
    }
    SavedAndAdded add (int semitones, std::vector<vt::SliceMarker> markers = {})
    {
        SaveAndAddRequest rq { recipe (semitones), 7, "Amen", { folder, std::nullopt }, std::move (markers) };
        auto r = saveAndAdd (org, {}, rq);
        REQUIRE (r.ok());
        REQUIRE (r->variation.has_value());
        return *r;
    }
    InLibrary look (const VirtualSampleRecord& v, int semitones, const std::vector<SliceMarker>& markers = {})
    {
        const auto r = recipe (semitones);
        return inLibrary (*db, v.id, v.uuid, r, sv::recipe::recipeHash (r), markers);
    }
};
vt::SliceMarker at (std::int64_t frame, std::string by = "user") { vt::SliceMarker m; m.startFrame = frame; m.detector = std::move (by); return m; }
} // namespace

TEST_CASE ("saved state: undone, redone, deleted, put back and deleted for good", "[editor][saved-state]")
{
    Lib l;
    const auto v = *l.add (3).variation;
    CHECK (l.look (v, 3).state == State::same);
    CHECK (l.look (v, 4).state == State::otherRecipe);
    CHECK (l.look (v, 4).recipeHash == sv::recipe::recipeHash (l.recipe (3)));
    REQUIRE (l.org.undo().ok());
    CHECK (l.look (v, 3).state == State::gone);
    CHECK (l.look (v, 3).recipeHash.empty());
    REQUIRE (l.org.redo().ok());
    CHECK (l.look (v, 3).state == State::same);
    REQUIRE (vt::moveVirtualSamplesToRecentlyDeleted (l.org, {}, { v.id }).ok());
    CHECK (l.look (v, 3).state == State::gone);
    REQUIRE (vt::putBackVirtualSamples (l.org, {}, { v.id }).ok());
    CHECK (l.look (v, 3).state == State::same);
    REQUIRE (vt::moveVirtualSamplesToRecentlyDeleted (l.org, {}, { v.id }).ok());
    REQUIRE (vt::deleteVirtualSamplesNow (l.org, {}, { v.id }).ok());
    CHECK (l.look (v, 3).state == State::gone);
}

TEST_CASE ("saved state: the same step number, label and even the same row number for another edit", "[editor][saved-state]")
{
    Lib l;
    const auto first = *l.add (3).variation;
    const auto step = l.org.undoTopId();
    const auto label = l.org.undoLabel();
    REQUIRE (l.org.undo().ok());
    const auto second = *l.add (5).variation;
    CHECK (l.org.undoTopId() == step);
    CHECK (l.org.undoLabel() == label);
    CHECK (l.look (first, 3).state == State::gone);
    CHECK (l.look (second, 5).state == State::same);
    // the number alone is no identity
    auto stranger = second;
    stranger.uuid = first.uuid;
    CHECK (l.look (stranger, 5).state == State::gone);
}

TEST_CASE ("saved state: another version from elsewhere, and slice markers", "[editor][saved-state]")
{
    Lib l;
    const auto v = *l.add (2, { at (0), at (1000), at (2000, "equal") }).variation;
    const SliceMarker a { 1000, "user", {}, {}, {} }, b { 2000, "equal", {}, {}, {} };
    CHECK (l.look (v, 2, { a, b }).state == State::same);
    CHECK (l.look (v, 2, { a }).state == State::otherMarkers);
    CHECK (l.look (v, 2).state == State::otherMarkers);
    auto moved = b; moved.frame = 2001;
    CHECK (l.look (v, 2, { a, moved }).state == State::otherMarkers);
    auto by = b; by.detector = "user";
    CHECK (l.look (v, 2, { a, by }).state == State::otherMarkers);
    auto linked = a; linked.sliceId = 99;                                         // the links are the library's, not an edit
    CHECK (l.look (v, 2, { linked, b }).state == State::same);
    REQUIRE (vt::saveSliceMarkers (l.org, {}, v.id, { at (0), at (1000) }).ok());
    CHECK (l.look (v, 2, { a, b }).state == State::otherMarkers);
    REQUIRE (l.org.undo().ok());
    CHECK (l.look (v, 2, { a, b }).state == State::same);
    REQUIRE (RecipeStore (*l.db).save (v.id, l.recipe (9)).ok());
    CHECK (l.look (v, 2, { a, b }).state == State::otherRecipe);
}

TEST_CASE ("saved state: a library that cannot be read is never taken for saved; what one look costs", "[editor][saved-state]")
{
    Lib l;
    const auto v = *l.add (3, { at (0), at (1000) }).variation;
    const std::vector<SliceMarker> m { { 1000, "user", {}, {}, {} } };
    const auto r = l.recipe (3);
    const auto hash = sv::recipe::recipeHash (r);
    const auto began = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) REQUIRE (inLibrary (*l.db, v.id, v.uuid, r, hash, m).same());
    std::printf ("one look: %.1f microseconds\n", std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - began).count() / 1000);
    l.db->exec ("ALTER TABLE virtual_slices RENAME TO away");
    CHECK (l.look (v, 3, m).state == State::unreadable);
    l.db->exec ("ALTER TABLE away RENAME TO virtual_slices");
    CHECK (l.look (v, 3, m).state == State::same);
    auto empty = sv::db::Database::openInMemory();
    CHECK (inLibrary (*empty, v.id, v.uuid, r, hash, m).state == State::unreadable);
}
