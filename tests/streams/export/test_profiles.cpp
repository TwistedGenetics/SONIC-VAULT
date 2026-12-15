// Export profiles feed the planner (schema/export-profiles). Only the profiles' proposed export blocks are
// exercised here; their device facts are unverified and nothing is claimed compatible.
#include "ExportTestSupport.h"
#include "sv/export/Profiles.h"
#include "sv/export/Unicode.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

namespace {

std::vector<fs::path> profileFiles()
{
    std::vector<fs::path> out;
    for (auto& e : fs::directory_iterator (svtest::sourceDir() / "schema/export-profiles"))
        if (e.path().extension() == ".json" && e.path().filename() != "export-profile.schema.json") out.push_back (e.path());
    std::sort (out.begin(), out.end());
    return out;
}

struct Tree
{
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    Tree()
    {
        root = tree.add ("Pack");
        const auto bass = tree.add ("B\xC3\xA4sse: Reese/Sub", root);
        const auto drums = tree.add ("Drums", root);
        auto item = [&] (std::int64_t id, std::string name)
        {
            ItemInfo i;
            i.ref = { ItemRef::Kind::sample, id };
            i.name = name;
            i.originalFileName = name + ".wav";
            i.sourceContentHash = sv::contracts::hashText (std::string (32, 'a'));
            i.sampleRate = 48000; i.bitDepth = 24; i.channels = 2; i.frames = 48000; i.bytes = 288044;
            return cat.add (i);
        };
        tree.addItem (bass, item (1, "Dark R\xC3\xA9" "ese \xE2\x80\x93 F# (very long descriptive name)"));
        tree.addItem (bass, item (2, "Sub?*"));
        tree.addItem (drums, item (3, "Amen Break 170"));
        tree.addItem (drums, item (4, "amen break 170"));
    }
};

bool isAscii (const std::string& s)
{
    for (unsigned char c : s) if (c >= 0x80) return false;
    return true;
}

} // namespace

TEST_CASE ("every shipped profile loads and plans without errors", "[export][profiles]")
{
    const auto files = profileFiles();
    REQUIRE (files.size() == 9);
    for (const auto& f : files)
    {
        INFO (sv::pathToUtf8 (f.filename()));
        ProfileInfo info;
        ExportSettings base;
        base.pack.name = "Test Pack";
        auto s = settingsFromProfile (readBytes (f), base, &info);
        REQUIRE (s.ok());
        CHECK (info.id + ".json" == sv::pathToUtf8 (f.filename()));
        CHECK (info.compatibility == "untested");
        CHECK (info.status == "draft");
        CHECK (s->pack.name == "Test Pack");

        Tree t;
        auto plan = planExport (t.tree, t.cat, t.root, *s);
        REQUIRE (plan.ok());
        for (const auto& i : plan->issues) if (i.severity == PlanIssue::Severity::error) UNSCOPED_INFO (i.code << ": " << i.detail);
        CHECK_FALSE (plan->hasErrors());
        for (const auto& item : plan->items)
        {
            CHECK_FALSE (item.skipped);
            CHECK (componentFits (item.fileName, s->rules));
            if (s->rules.charset == Charset::ascii) CHECK (isAscii (item.relativePath));
            // Every component is already clean for the target (sanitising it again changes nothing).
            for (const auto& part : sv::split (item.relativePath, '/'))
                CHECK (sanitiseComponent (part, s->rules).text == part);
            if (s->rules.maxNameChars)
            {
                const auto stem = item.fileName.substr (0, item.fileName.rfind ('.'));
                CHECK (unicode::decode (stem).size() <= s->rules.maxNameChars);
            }
        }
        // Converting profiles render the 48 kHz originals; keeping profiles copy them.
        if (s->audio.mode == AudioTarget::Mode::convert && s->audio.sampleRate == 44100)
            CHECK (plan->items[0].method == PlannedItem::Method::render);
        if (s->audio.mode == AudioTarget::Mode::keepOriginal)
            CHECK (plan->items[0].method == PlannedItem::Method::copy);
    }
}

TEST_CASE ("profiles with unknown formats or unimplemented options are refused; manifest placements and program formats load", "[export][profiles]")
{
    const auto good = readBytes (svtest::sourceDir() / "schema/export-profiles/sfz.json");
    REQUIRE (settingsFromProfile (good, {}).ok());
    auto replaced = [&] (const std::string& from, const std::string& to)
    {
        auto s = good;
        const auto pos = s.find (from);
        REQUIRE (pos != std::string::npos);
        return s.replace (pos, from.size(), to);
    };
    auto refused = [] (const std::string& text)
    {
        auto r = settingsFromProfile (text, {});
        return ! r.ok() && r.error().code == errc::invalidProfile;
    };
    CHECK (refused ("not json"));
    CHECK (refused (replaced ("\"export-profile/1.0\"", "\"export-profile/9.0\"")));
    CHECK (refused (replaced ("\"manifest\": \"inside\"", "\"manifest\": \"elsewhere\"")));
    // D-51: XPM is now implemented (program-xpm/0.1, hardware compatibility unverified); a format that is not
    // implemented (Polyend's .pti instruments) is still refused.
    CHECK (refused (replaced ("\"program_formats\": [\n      \"sfz\"\n    ]", "\"program_formats\": [\"pti\"]")));
    auto xpm = settingsFromProfile (replaced ("\"program_formats\": [\n      \"sfz\"\n    ]", "\"program_formats\": [\"xpm\"]"), {});
    REQUIRE (xpm.ok());
    CHECK (xpm->programFormats == std::vector<std::string> { "xpm" });
    auto beside = settingsFromProfile (replaced ("\"manifest\": \"inside\"", "\"manifest\": \"beside\""), {});
    REQUIRE (beside.ok());
    CHECK (beside->manifest == ManifestPlacement::beside);
    auto sfz = settingsFromProfile (good, {});
    REQUIRE (sfz.ok());
    CHECK (sfz->programFormats == std::vector<std::string> { "sfz" });
    CHECK (refused (replaced ("\"file_system\": \"apfs\"", "\"file_system\": \"zfs\"")));
    CHECK (refused (replaced ("\"file_template\": \"{name}\"", "\"file_template\": \"{nope}\"")));
    CHECK (refused (replaced ("\"hierarchy\": \"tree\"", "\"hierarchy\": \"deep\"")));
}
