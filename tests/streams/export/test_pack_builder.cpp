// The pack builder's model (PackBuilder.h; D-51 §2, owner question F-13): pack details, naming-template
// editing and pitched variations. No screen is involved; the screens are proposals until approved.
#include "sv/export/PackBuilder.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <optional>
#include <set>

using namespace sv::exp;

namespace {

PackDetails details()
{
    PackDetails d;
    d.pack.name = "Night Drive Breaks";
    d.pack.shortName = "NDB";
    d.pack.manufacturer = "Example Audio";
    d.pack.version = "1.0.2";
    d.pack.description = "Breaks and basses.\nSecond line, with \"quotes\" and a tab\there.";
    d.pack.genre = "Jungle";
    d.fileTemplate = "{pack_short}_{category=Other}_{root}_{n:03}";
    return d;
}

const DetailIssue* find (const std::vector<DetailIssue>& issues, const std::string& code)
{
    for (const auto& i : issues) if (i.code == code) return &i;
    return nullptr;
}

} // namespace

TEST_CASE ("pack details: a complete set has no issue; each rule is reported with its field", "[export][packbuilder]")
{
    const auto apfs = NameRules::forFs (TargetFs::apfs);
    CHECK (checkPackDetails (details(), apfs).empty());

    auto d = details();
    d.pack.name.clear();
    auto issues = checkPackDetails (d, apfs);
    REQUIRE (find (issues, "name-empty") != nullptr);
    CHECK (find (issues, "name-empty")->severity == DetailIssue::Severity::warning);
    CHECK_FALSE (hasErrors (issues));

    for (const char* bad : { "1.", ".1", "1..2", "1.2.3.4", "v1", "1.0-beta", "1234567890" })
    {
        d = details();
        d.pack.version = bad;
        INFO (bad);
        issues = checkPackDetails (d, apfs);
        REQUIRE (find (issues, "version-format") != nullptr);
        CHECK (find (issues, "version-format")->field == "version");
        CHECK (hasErrors (issues));
    }
    for (const char* good : { "", "1", "1.0", "12.0.345" })
    {
        d = details();
        d.pack.version = good;
        INFO (good);
        CHECK (checkPackDetails (d, apfs).empty());
    }

    d = details();
    d.pack.manufacturer = std::string ("Bad\x01" "Name");
    issues = checkPackDetails (d, apfs);
    REQUIRE (find (issues, "control-character") != nullptr);
    CHECK (find (issues, "control-character")->field == "manufacturer");
    d = details();
    d.pack.name = "line\nbreak";                                   // only the description may hold line breaks
    CHECK (find (checkPackDetails (d, apfs), "control-character") != nullptr);

    d = details();
    d.pack.genre = std::string ("\xC3\x28");                       // not UTF-8
    REQUIRE (find (checkPackDetails (d, apfs), "not-utf8") != nullptr);

    d = details();
    d.pack.name = std::string (packNameMaxChars, 'a');
    CHECK (checkPackDetails (d, apfs).empty());
    d.pack.name += "a";
    REQUIRE (find (checkPackDetails (d, apfs), "too-long") != nullptr);
    d = details();
    std::string umlauts;                                           // the limit counts characters, not bytes
    for (std::size_t i = 0; i < packShortNameMaxChars; ++i) umlauts += "\xC3\xA4";
    d.pack.shortName = umlauts;
    CHECK (find (checkPackDetails (d, apfs), "too-long") == nullptr);

    d = details();
    d.fileTemplate = "{nme}";
    issues = checkPackDetails (d, apfs);
    REQUIRE (find (issues, "template-invalid") != nullptr);
    CHECK (find (issues, "template-invalid")->message.find ("position 0") != std::string::npos);
    CHECK (hasErrors (issues));

    // A short name the target would write differently is a warning, with what it becomes.
    d = details();
    d.pack.shortName = "N/D:B";
    issues = checkPackDetails (d, NameRules::forFs (TargetFs::fat32));
    REQUIRE (find (issues, "short-name-changed") != nullptr);
    CHECK (find (issues, "short-name-changed")->message.find ("N_D_B") != std::string::npos);
    CHECK_FALSE (hasErrors (issues));
}

TEST_CASE ("pack details: JSON round trip is exact and canonical; another format or a missing member is refused", "[export][packbuilder]")
{
    const auto d = details();
    const auto text = packDetailsToJson (d);
    auto back = packDetailsFromJson (text);
    REQUIRE (back.ok());
    CHECK (*back == d);
    CHECK (packDetailsToJson (*back) == text);                    // canonical: the same bytes again
    const auto v = sv::json::parse (text);
    REQUIRE (v.has_value());
    CHECK ((*v)["format"].asString() == packDetailsVersion);
    CHECK ((*v)["pack"]["short_name"].asString() == "NDB");

    auto refused = [] (const std::string& json) { auto r = packDetailsFromJson (json); return ! r.ok() && r.error().code == errc::invalidArgument; };
    CHECK (refused ("not json"));
    CHECK (refused ("[]"));
    CHECK (refused (R"({"format":"pack-details/2.0","pack":{},"file_template":"{name}"})"));
    CHECK (refused (R"({"format":"pack-details/1.0","file_template":"{name}"})"));
    // every member is needed: a missing or mistyped one is an error, never a default
    for (const char* member : { "name", "short_name", "manufacturer", "version", "description", "genre" })
    {
        auto pack = sv::json::Value::object();
        for (const char* m : { "name", "short_name", "manufacturer", "version", "description", "genre" })
            if (std::string (m) != member) pack.set (m, "x");
        auto document = [] (const sv::json::Value& p)
        {
            auto root = sv::json::Value::object();
            root.set ("format", packDetailsVersion);
            root.set ("pack", p);
            root.set ("file_template", "{name}");
            return sv::json::write (root);
        };
        INFO (member);
        CHECK (refused (document (pack)));                         // missing
        pack.set (member, 3);
        CHECK (refused (document (pack)));                         // a number where text is needed
    }
    CHECK (refused (R"({"format":"pack-details/1.0","pack":{"name":"","short_name":"","manufacturer":"","version":"","description":"","genre":""}})"));

    ExportSettings base;
    base.hierarchy = Hierarchy::flat;
    base.profileId = "polyend-tracker";
    const auto s = withPackDetails (base, d);
    CHECK (s.pack.name == d.pack.name);
    CHECK (s.fileTemplate == d.fileTemplate);
    CHECK (s.hierarchy == Hierarchy::flat);                       // nothing else is touched
    CHECK (s.profileId == "polyend-tracker");
}

TEST_CASE ("template editing: the token list is the language's; every example parses", "[export][packbuilder][naming]")
{
    const auto& known = NamingTemplate::tokens();
    const auto& listed = templateTokens();
    CHECK (listed.size() == known.size());
    std::set<std::string> seen;
    for (const auto& t : listed)
    {
        INFO (t.token);
        REQUIRE (known.count (t.token) == 1);
        CHECK (known.find (t.token)->second == t.kind);
        CHECK (seen.insert (t.token).second);                     // listed once
        CHECK_FALSE (t.meaning.empty());
        CHECK (NamingTemplate::parse (t.example).ok());
        CHECK (t.example.find ("{" + t.token) != std::string::npos);
    }
}

TEST_CASE ("template editing: the preview gives the target's names, the missing values, what was changed and the clashes",
           "[export][packbuilder][naming]")
{
    auto item = [] (const char* name, std::optional<int> root, int n)
    {
        PreviewItem i;
        i.values["name"] = TemplateValue::ofText (name);
        i.values["pack_short"] = TemplateValue::ofText ("NDB");
        if (root) i.values["root"] = TemplateValue::ofNote (*root);
        i.values["n"] = TemplateValue::ofInteger (n);
        return i;
    };
    const std::vector<PreviewItem> items { item ("Reese: Dark", 41, 1), item ("Sub", std::nullopt, 2), item ("KICK", 36, 3), item ("kick", 36, 3) };

    auto fat = NameRules::forFs (TargetFs::fat32);
    auto names = previewNames ("{pack_short}_{name}_{root}_{n:03}", items, fat);
    REQUIRE (names.ok());
    REQUIRE (names->size() == 4);
    CHECK ((*names)[0].rendered == "NDB_Reese: Dark_F1_001");
    CHECK ((*names)[0].fileName == "NDB_Reese_ Dark_F1_001.wav");    // ':' is not allowed on FAT32
    CHECK_FALSE ((*names)[0].notes.empty());
    CHECK ((*names)[0].missing.empty());
    CHECK ((*names)[1].missing == std::vector<std::string> { "root" });
    CHECK ((*names)[1].fileName == "NDB_Sub_002.wav");               // the separator beside the missing value is dropped
    CHECK ((*names)[1].notes.empty());
    // FAT32 does not tell KICK from kick: each clashes with the other; APFS-style counting is the target's own.
    CHECK ((*names)[2].clashes == 1);
    CHECK ((*names)[3].clashes == 1);
    CHECK ((*names)[0].clashes == 0);
    auto ext4 = NameRules::forFs (TargetFs::ext4);
    auto sensitive = previewNames ("{pack_short}_{name}_{root}_{n:03}", items, ext4);
    REQUIRE (sensitive.ok());
    CHECK ((*sensitive)[2].clashes == 0);
    CHECK ((*sensitive)[0].fileName == "NDB_Reese: Dark_F1_001.wav");

    // A device's name limit shortens the name and keeps the extension; the preview says whether it fits.
    auto device = fat;
    device.maxNameChars = 12;
    device.charLimitIncludesExtension = false;
    auto shortNames = previewNames ("{name}_{n:03}", { item ("A very long descriptive name", 36, 7) }, device);
    REQUIRE (shortNames.ok());
    CHECK ((*shortNames)[0].fits);
    const auto& fitted = (*shortNames)[0].fileName;
    REQUIRE (fitted.size() > 4);
    CHECK (fitted.size() <= 12 + 4);
    CHECK (fitted.substr (fitted.size() - 4) == ".wav");
    CHECK (componentFits (fitted, device));

    // The same preview as the planner's own steps: template, sanitise, fit.
    auto t = NamingTemplate::parse ("{pack_short}_{name}_{root}_{n:03}");
    REQUIRE (t.ok());
    for (std::size_t i = 0; i < items.size(); ++i)
        CHECK ((*names)[i].fileName == fitComponent (sanitiseComponent (t->render (items[i].values).text, fat).text, {}, ".wav", fat));

    auto bad = previewNames ("{name", items, fat);
    REQUIRE_FALSE (bad.ok());
    CHECK (bad.error().code == errc::invalidTemplate);
    CHECK (previewNames ("{name}", {}, fat)->empty());
}

TEST_CASE ("variations: chromatic, scale and picked notes from one source, named from a template", "[export][packbuilder][variations]")
{
    VariationSpec s;
    s.sourceRootMidi = 41;        // F1 (C3 = middle C)
    s.lowMidi = 36; s.highMidi = 48;
    auto v = planVariations ("Reese", s);
    REQUIRE (v.ok());
    REQUIRE (v->size() == 13);
    CHECK (v->front().midi == 36);
    CHECK (v->front().semitones == -5);
    CHECK (v->front().name == "Reese_C1");
    CHECK ((*v)[5].semitones == 0);                                // the source's own note is included by default
    CHECK ((*v)[5].name == "Reese_F1");
    CHECK (v->back().midi == 48);
    CHECK (v->back().semitones == 7);
    for (std::size_t i = 1; i < v->size(); ++i) CHECK ((*v)[i].midi == (*v)[i - 1].midi + 1);

    s.includeSource = false;
    v = planVariations ("Reese", s);
    REQUIRE (v.ok());
    CHECK (v->size() == 12);
    CHECK (std::none_of (v->begin(), v->end(), [] (const Variation& x) { return x.semitones == 0; }));

    // A scale: F minor pentatonic (F, G#, A#, C, D#) between C1 and C3.
    s = {};
    s.sourceRootMidi = 41;
    s.lowMidi = 36; s.highMidi = 60;
    s.steps = VariationSpec::Steps::scale;
    s.pitchClasses = { 5, 8, 10, 0, 3, 5 };                        // a class given twice counts once
    v = planVariations ("Reese", s);
    REQUIRE (v.ok());
    REQUIRE (v->size() == 11);
    for (const auto& x : *v) CHECK ((x.midi % 12 == 5 || x.midi % 12 == 8 || x.midi % 12 == 10 || x.midi % 12 == 0 || x.midi % 12 == 3));
    CHECK ((*v)[0].name == "Reese_C1");
    CHECK ((*v)[1].name == "Reese_D#1");

    // Picked notes, in any order and given twice: made once, lowest first; other names and conventions.
    s = {};
    s.sourceRootMidi = 60;
    s.steps = VariationSpec::Steps::pick;
    s.notes = { 72, 48, 60, 48 };
    s.nameTemplate = "{name} {n:02} of {count} ({root_midi})";
    v = planVariations ("Pad", s);
    REQUIRE (v.ok());
    REQUIRE (v->size() == 3);
    CHECK ((*v)[0].name == "Pad 01 of 3 (48)");
    CHECK ((*v)[2].name == "Pad 03 of 3 (72)");
    CHECK ((*v)[2].semitones == 12);
    TemplateOptions c4;
    c4.noteNaming = sv::NoteNaming::c4IsMiddleC;
    c4.accidental = Accidental::flat;
    s.notes = { 61 };
    s.nameTemplate = "{name}_{root}";
    v = planVariations ("Pad", s, c4);
    REQUIRE (v.ok());
    CHECK (v->front().name == "Pad_Db4");
}

TEST_CASE ("variations: what cannot be made is refused, never trimmed", "[export][packbuilder][variations]")
{
    auto code = [] (const VariationSpec& s) { auto v = planVariations ("X", s); return v.ok() ? std::string ("ok") : v.error().code; };
    VariationSpec s;
    CHECK (code (s) == "ok");
    s.lowMidi = 72; s.highMidi = 48;
    CHECK (code (s) == errc::invalidArgument);                     // the range the wrong way round
    s = {}; s.highMidi = 128;
    CHECK (code (s) == errc::invalidArgument);
    s = {}; s.sourceRootMidi = -1;
    CHECK (code (s) == errc::invalidArgument);
    s = {}; s.steps = VariationSpec::Steps::scale;
    CHECK (code (s) == errc::invalidArgument);                     // a scale without notes
    s.pitchClasses = { 12 };
    CHECK (code (s) == errc::invalidArgument);
    s = {}; s.steps = VariationSpec::Steps::pick;
    CHECK (code (s) == errc::invalidArgument);                     // nothing picked
    s.notes = { 200 };
    CHECK (code (s) == errc::invalidArgument);
    // Further than the recipe's transposition limit: refused, with the note named.
    s = {}; s.sourceRootMidi = 12; s.lowMidi = 12; s.highMidi = 12 + variationMaxSemitones;
    CHECK (code (s) == "ok");
    s.highMidi = 12 + variationMaxSemitones + 1;
    auto far = planVariations ("X", s);
    REQUIRE_FALSE (far.ok());
    CHECK (far.error().code == errc::invalidArgument);
    CHECK (far.error().message.find ("48 semitones") != std::string::npos);
    // Only the source's note, and it is left out: nothing to make.
    s = {}; s.lowMidi = 60; s.highMidi = 60; s.includeSource = false;
    CHECK (code (s) == errc::invalidArgument);
    // Names: a template that does not parse, another token, an empty name, two variations with one name.
    s = {}; s.nameTemplate = "{name";
    CHECK (code (s) == errc::invalidTemplate);
    s = {}; s.nameTemplate = "{name}_{tempo}";
    CHECK (code (s) == errc::invalidTemplate);
    s = {}; s.nameTemplate = "{name}";
    CHECK (code (s) == errc::nameCollision);
    s.lowMidi = 60; s.highMidi = 60;
    CHECK (code (s) == "ok");                                      // one variation: its name cannot clash
}
