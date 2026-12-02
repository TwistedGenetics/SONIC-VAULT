// Naming templates, file-system sanitising, length fitting and collision keys (architecture §5).
#include "sv/export/NameRules.h"
#include "sv/export/NamingTemplate.h"
#include "sv/export/Unicode.h"

#include <catch2/catch_test_macros.hpp>

using namespace sv::exp;

namespace {
std::string render (std::string_view tmpl, const TemplateValues& v, TemplateOptions o = {})
{
    auto t = NamingTemplate::parse (tmpl);
    REQUIRE (t.ok());
    return t->render (v, o).text;
}

bool parseFails (std::string_view tmpl)
{
    auto t = NamingTemplate::parse (tmpl);
    return ! t.ok() && t.error().code == errc::invalidTemplate;
}
} // namespace

TEST_CASE ("template grammar: errors are rejected with a position", "[export][naming]")
{
    CHECK (parseFails (""));
    CHECK (parseFails ("{nme}"));
    CHECK (parseFails ("{name|shout}"));
    CHECK (parseFails ("{name"));
    CHECK (parseFails ("name}"));
    CHECK (parseFails ("{section}/{name}"));
    CHECK (parseFails ("{name=a/b}"));
    CHECK (parseFails ("{name:03}"));       // width does not apply to text
    CHECK (parseFails ("{tempo:03}"));      // decimals use .N
    CHECK (parseFails ("{n:.2}"));
    CHECK (parseFails ("{n:{x}}"));
    auto t = NamingTemplate::parse ("ab{bogus}");
    REQUIRE_FALSE (t.ok());
    CHECK (t.error().message.find ("position 2") != std::string::npos);
    CHECK (NamingTemplate::parse ("{{literal}}_{name}").ok());
}

TEST_CASE ("template rendering: tokens, formats, filters, defaults", "[export][naming]")
{
    TemplateValues v;
    v["pack_short"] = TemplateValue::ofText ("TGJ");
    v["category"] = TemplateValue::ofText ("Bass");
    v["root"] = TemplateValue::ofNote (30);
    v["n"] = TemplateValue::ofInteger (7);
    v["name"] = TemplateValue::ofText ("Dark Reese");
    v["tempo"] = TemplateValue::ofDecimal (174);

    TemplateOptions c4;
    c4.noteNaming = sv::NoteNaming::c4IsMiddleC;
    // Doc 09: root F#1 = MIDI 30 in the C4 = 60 convention.
    CHECK (render ("{pack_short}_{category}_{root}_{n:03}", v, c4) == "TGJ_Bass_F#1_007");
    CHECK (render ("{root}", v) == "F#0");   // C3 = middle C (D-12 interim default)
    TemplateOptions flats = c4; flats.accidental = Accidental::flat;
    TemplateOptions sharpS = c4; sharpS.accidental = Accidental::sharpS;
    CHECK (render ("{root}", v, flats) == "Gb1");
    CHECK (render ("{root}", v, sharpS) == "Fs1");
    CHECK (render ("{name|upper}", v) == "DARK REESE");
    CHECK (render ("{name|lower|nospace}", v) == "dark_reese");
    CHECK (render ("{tempo}bpm", v) == "174bpm");
    CHECK (render ("{tempo:.1}", v) == "174.0");
    CHECK (render ("{{x}}{n}", v) == "{x}7");
    CHECK (render ("{key=NoKey}_{name}", v) == "NoKey_Dark Reese");
    CHECK (render ("{n:3}", v) == "007");
}

TEST_CASE ("note names agree with sv_core's midiNoteName in both conventions", "[export][naming]")
{
    for (int m = 0; m < 128; ++m)
    {
        CHECK (noteName (m, sv::NoteNaming::c3IsMiddleC, Accidental::sharpHash) == sv::midiNoteName (m, sv::NoteNaming::c3IsMiddleC));
        CHECK (noteName (m, sv::NoteNaming::c4IsMiddleC, Accidental::sharpHash) == sv::midiNoteName (m, sv::NoteNaming::c4IsMiddleC));
    }
    CHECK (noteName (60, sv::NoteNaming::c3IsMiddleC, Accidental::sharpHash) == "C3");
    CHECK (noteName (0, sv::NoteNaming::c3IsMiddleC, Accidental::sharpHash) == "C-2");
    CHECK (noteName (128, sv::NoteNaming::c3IsMiddleC, Accidental::sharpHash).empty());
}

TEST_CASE ("missing values drop one adjacent separator and are reported", "[export][naming]")
{
    TemplateValues v;
    v["name"] = TemplateValue::ofText ("Kick");
    auto t = NamingTemplate::parse ("{category}_{name}");
    REQUIRE (t.ok());
    const auto r = t->render (v);
    CHECK (r.text == "Kick");
    REQUIRE (r.missing.size() == 1);
    CHECK (r.missing[0] == "category");
    CHECK (render ("{name}_{key}", v) == "Kick");
    CHECK (render ("{name} - {key}", v) == "Kick -");      // only one separator is dropped
    CHECK (render ("x_{key}_{category}_y", v) == "x_y");
    CHECK (render ("{key}{category}_{name}", v) == "Kick");
    v["category"] = TemplateValue::ofText ("");             // empty text counts as missing
    CHECK (render ("{category}_{name}", v) == "Kick");
}

TEST_CASE ("decimal formatting is locale-independent", "[export][naming]")
{
    CHECK (formatDecimal (174) == "174");
    CHECK (formatDecimal (172.5) == "172.5");
    CHECK (formatDecimal (172.25) == "172.25");
    CHECK (formatDecimal (170.04) == "170.04");
    CHECK (formatDecimal (99.999) == "100");
    CHECK (formatDecimal (-1.5) == "-1.5");
    CHECK (formatDecimal (87.5, 2) == "87.50");
    CHECK (formatDecimal (87.5, 0) == "88");
}

TEST_CASE ("sanitising per target file system", "[export][naming]")
{
    const auto apfs = NameRules::forFs (TargetFs::apfs);
    const auto fat = NameRules::forFs (TargetFs::fat32);
    const auto exfat = NameRules::forFs (TargetFs::exfat);
    const auto ext4 = NameRules::forFs (TargetFs::ext4);

    CHECK (sanitiseComponent ("a/b:c", apfs).text == "a_b_c");
    CHECK (sanitiseComponent ("a:b", ext4).text == "a:b");
    CHECK (sanitiseComponent ("Kick \"Hard\" <1>?", fat).text == "Kick _Hard_ _1__");
    CHECK (sanitiseComponent ("a*b|c\\d", exfat).text == "a_b_c_d");
    CHECK (sanitiseComponent ("Name...", fat).text == "Name");
    CHECK (sanitiseComponent ("Name...", apfs).text == "Name...");
    CHECK (sanitiseComponent (".hidden", apfs).text == "hidden");
    CHECK (sanitiseComponent ("  padded  ", apfs).text == "padded");
    CHECK (sanitiseComponent ("tab\tand\nnewline", apfs).text == "tabandnewline");
    CHECK (sanitiseComponent ("", apfs).text == "untitled");
    CHECK (sanitiseComponent ("...", fat).text == "untitled");
    CHECK (sanitiseComponent ("CON", fat).text == "CON_");
    CHECK (sanitiseComponent ("lpt9", fat).text == "lpt9_");
    CHECK (sanitiseComponent ("con.wav", fat).text == "con_.wav");
    CHECK (sanitiseComponent ("CONSOLE", fat).text == "CONSOLE");
    CHECK (sanitiseComponent ("CON", apfs).text == "CON");
    // NFC on write: decomposed é becomes precomposed
    CHECK (sanitiseComponent ("Caf" "e\xCC\x81", apfs).text == "Caf\xC3\xA9");
    auto ascii = apfs;
    ascii.charset = Charset::ascii;
    CHECK (sanitiseComponent ("Caf\xC3\xA9 Stra\xC3\x9F" "e", ascii).text == "Cafe Strasse");
    auto underscores = fat;
    underscores.spacesToUnderscores = true;
    CHECK (sanitiseComponent ("Dark Reese", underscores).text == "Dark_Reese");
    const auto notes = sanitiseComponent ("a:b", fat).notes;
    CHECK_FALSE (notes.empty());
}

TEST_CASE ("length fitting keeps the suffix and extension and never splits a character", "[export][naming]")
{
    // APFS counts UTF-8 bytes: 200 x é (2 bytes each) must be cut to fit 255 bytes with ".wav".
    std::string longStem;
    for (int i = 0; i < 200; ++i) longStem += "\xC3\xA9";
    const auto apfs = NameRules::forFs (TargetFs::apfs);
    bool fits = false;
    const auto a = fitComponent (longStem, "_12", ".wav", apfs, &fits);
    CHECK (fits);
    CHECK (a.size() <= 255);
    CHECK (a.size() >= 250);
    CHECK (a.substr (a.size() - 7) == "_12.wav");
    bool valid = false;
    (void) unicode::decode (a, &valid);
    CHECK (valid);
    CHECK (componentFits (a, apfs));

    // FAT counts UTF-16 units: an emoji is 2 units.
    std::string emoji;
    for (int i = 0; i < 200; ++i) emoji += "\xF0\x9F\x98\x80";
    const auto fat = NameRules::forFs (TargetFs::fat32);
    const auto f = fitComponent (emoji, "", ".wav", fat, &fits);
    CHECK (fits);
    CHECK (unicode::utf16Units (unicode::decode (f)) <= 255);
    CHECK (unicode::utf16Units (unicode::decode (f)) >= 254);

    // Device limit in characters, not counting the extension.
    auto device = fat;
    device.maxNameChars = 16;
    device.charLimitIncludesExtension = false;
    CHECK (fitComponent ("Long Sample Name", "", ".wav", device) == "Long Sample Name.wav");
    CHECK (fitComponent ("Long Sample Name", "_2", ".wav", device) == "Long Sample Na_2.wav");
    CHECK (fitComponent ("Big Kick Drums", "_10", ".wav", device) == "Big Kick Drum_10.wav");
    // Cutting before a space leaves no dangling space: "Long Sample " → "Long Sample"
    device.maxNameChars = 14;
    CHECK (fitComponent ("Long Sample Name", "_2", ".wav", device) == "Long Sample_2.wav");

    // q + combining acute has no precomposed form: cut as one cluster.
    auto three = apfs;
    three.maxNameChars = 3;
    three.charLimitIncludesExtension = false;
    CHECK (fitComponent ("abq\xCC\x81", "", "", three) == "ab");

    // A suffix and extension that alone exceed the limit are reported, not cut.
    auto tiny = apfs;
    tiny.maxNameChars = 4;
    CHECK (fitComponent ("Kick", "_100", ".wav", tiny, &fits) == "K_100.wav");
    CHECK_FALSE (fits);
}

TEST_CASE ("collision keys follow the target's case and normalisation rules", "[export][naming]")
{
    const auto apfs = NameRules::forFs (TargetFs::apfs);
    const auto ext4 = NameRules::forFs (TargetFs::ext4);
    CHECK (collisionKey ("Kick.wav", apfs) == collisionKey ("KICK.WAV", apfs));
    CHECK (collisionKey ("Kick.wav", ext4) != collisionKey ("KICK.WAV", ext4));
    CHECK (collisionKey ("\xC3\xA9", apfs) == collisionKey ("e\xCC\x81", apfs));   // NFC vs NFD
    CHECK (collisionKey ("\xC3\xA9", ext4) == collisionKey ("e\xCC\x81", ext4));
    CHECK (collisionKey ("Stra\xC3\x9F" "e", apfs) == collisionKey ("STRASSE", apfs));   // full folding (conservative)
    CHECK (collisionKey ("Snare", apfs) != collisionKey ("Snares", apfs));
}
