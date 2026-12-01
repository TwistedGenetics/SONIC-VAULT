// Final Phase 1 corrective cycle: pitch class kept apart from the octave (SV-R34) and loop/one-shot
// classification that agrees between the category and the type (SV-R33).
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/library/Edits.h"
#include "sv/library/NameParser.h"
#include "sv/search/Search.h"
#include "sv/platform/Platform.h"
#include <cstdlib>
#include <set>

using namespace svtest;
namespace lib = sv::library;

namespace {
std::unique_ptr<sv::db::Database> memoryDb()
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    return db;
}

bool hasSlug (const std::vector<lib::LabelHit>& v, const std::string& slug)
{
    for (auto& h : v) if (h.term.slug == slug) return true;
    return false;
}

const lib::LabelHit* primary (const lib::ParsedName& p) { return p.primaryCategory(); }
} // namespace

TEST_CASE ("Filename notes: pitch class, written octave and key are kept apart; sample numbers are never octaves (SV-R34)", "[library][parser][pitch]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    using M = lib::NoteHit::Mode;
    struct Case { const char* name; int pc; std::optional<int> octave; M mode; };
    const Case cases[] = {
        // The owner's example: "(6)" is a sample number, not an octave.
        { "AKOV_Bass_F# (6)", 6, std::nullopt, M::none },
        { "AKOV_Bass_F#_6", 6, std::nullopt, M::none },
        { "AKOV_Bass_F# 1", 6, std::nullopt, M::none },
        { "Bass F#-2", 6, std::nullopt, M::none },               // a hyphenated number is a sample number too
        { "Sample_C_(12)", 0, std::nullopt, M::none },
        { "Bass_Db_03", 1, std::nullopt, M::none },              // flats
        { "Bass_Bb", 10, std::nullopt, M::none },
        { "Pad_Eb_minor", 3, std::nullopt, M::minor },           // a mode written as its own word
        { "Lead C# Major", 1, std::nullopt, M::major },
        { "Pluck_F#maj", 6, std::nullopt, M::major },
        { "Reese_Bbm_174", 10, std::nullopt, M::minor },
        { "Stab_G#min", 8, std::nullopt, M::minor },
        // Explicit octaves: the digit is written with the note.
        { "Lead (C#3)", 1, 3, M::none },
        { "Sub_Gb2", 6, 2, M::none },
        { "SpeedGarageBassC1", 0, 1, M::none },
        { "AKOV_Bass_F#6", 6, 6, M::none },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto p = lib::parseName (v, c.name, {});
        REQUIRE (p.note);
        CHECK (p.note->pitchClass == c.pc);
        CHECK (p.note->octaveDigit == c.octave);
        CHECK (p.note->mode == c.mode);
    }
    // A separate number is a variation (sample number), not an octave.
    CHECK (lib::parseName (v, "AKOV_Bass_F# (6)", {}).variation == 6);
    CHECK (lib::parseName (v, "Sample_C_(12)", {}).variation == 12);
}

TEST_CASE ("Fm is F minor, never FM synthesis; FM and fm are FM synthesis (SV-R34)", "[library][parser][pitch]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    for (const char* name : { "Fm Bass", "Bass_Fm_140", "Fm Chord Stab", "Pad Fm" })
    {
        INFO (name);
        const auto p = lib::parseName (v, name, {});
        REQUIRE (p.note);
        CHECK (p.note->pitchClass == 5);
        CHECK (p.note->mode == lib::NoteHit::Mode::minor);
        CHECK_FALSE (hasSlug (p.categories, "bass.fm"));
    }
    for (const char* name : { "FM Bass 01", "fm_bass", "Bass FM Growl" })
    {
        INFO (name);
        const auto p = lib::parseName (v, name, {});
        CHECK (hasSlug (p.categories, "bass.fm"));
        CHECK_FALSE (p.note);
    }
}

TEST_CASE ("A bare instrument word is the instrument, not a loop; loops need loop evidence (SV-R33)", "[library][parser][content]")
{
    auto db = memoryDb();
    const auto v = lib::Vocabulary::load (*db);
    auto cat = [&] (const char* name) { auto p = lib::parseName (v, name, {}); return primary (p) ? primary (p)->term.slug : std::string(); };
    CHECK (cat ("AKOV_Bass_F# (6)") == "bass");
    CHECK (cat ("Vocal_Shout_01") == "vocals.shout");
    CHECK (cat ("Percussion_03") == "drums.percussion");
    CHECK (cat ("Drum_Sample_04") == "drums");
    CHECK (cat ("Bass Loop 174") == "loop.bass");
    CHECK (cat ("Drum_Loop_170") == "loop.drum");
    CHECK (cat ("Vocal Loop 02") == "loop.vocal");
    CHECK (cat ("Drum_Beat_174") == "loop.drum");                 // a listed synonym

    auto type = [&] (const char* name, double seconds)
    {
        static thread_local lib::ParsedName p;
        p = lib::parseName (v, name, {});
        static const std::vector<std::string> none;
        return lib::classifyContent ({ name, &none, seconds * 1000.0, "samples", &p, false });
    };
    // The reviewer's example: a short bass named with a note and a sample number. Length alone gives a
    // likely one-shot, marked as uncertain (confidence below 0.55), never a loop category.
    const auto akov = type ("AKOV_Bass_F# (6)", 0.8);
    CHECK (akov.type == "one_shot");
    CHECK (akov.confidence < 0.55);
    // A tempo in the name is weighed with the length: a bar at 174 BPM lasts 1.38 s, a whole number
    // of beats, so it is a loop; 1.0 s is 2.9 beats, so the tempo is not taken as loop evidence.
    CHECK (type ("Reese_174", 1.38).type == "loop");
    CHECK (type ("Reese_174", 1.38).reason.find ("4 beats") != std::string::npos);
    CHECK (type ("Dark_Reese_Bass_F#_174", 1.0).type == "one_shot");
    CHECK (type ("Dark_Reese_Bass_F#_174", 1.0).confidence < 0.55);
    CHECK (type ("Bass Loop 174", 5.5).type == "loop");
    CHECK (type ("Drum_Beat_174", 2.8).type == "loop");
    CHECK (type ("Amen_Break_170", 1.4).type == "break");
    const auto kick = type ("Kick_Punchy_01", 0.3);
    CHECK (kick.type == "one_shot");
    CHECK (kick.confidence >= 0.75);                               // drum hit naming, not length alone
    CHECK (type ("Bass_Stab_F#", 0.6).confidence >= 0.8);          // one-shot naming
    // Duration alone never makes a loop: a long file with no loop or tempo naming is not a loop.
    CHECK (type ("Bass_F#", 8.0).type == "unknown");
}

TEST_CASE ("Root note only from sampler metadata, measured pitch, a written octave or you; pitch class kept on its own (SV-R34)", "[library][scan][pitch]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    const auto dbFile = dir.path / "lib.sqlite";
    writeWav (root / "Bass" / "AKOV_Bass_F# (6).wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);   // F#, measured 46.25 Hz (MIDI 30)
    writeWav (root / "Bass" / "Noise_Bass_F# (2).wav", noise (0.4, 1.0, 44100, 7), 44100, 1);       // F#, no measurable pitch
    writeWav (root / "Lead" / "Lead_C#3.wav", noise (0.4, 1.0, 44100, 8), 44100, 1);                // explicit octave, no measurable pitch
    writeWav (root / "Bass" / "Sub_G_(4).wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);            // named G, measured F#
    writeWav (root / "Drums" / "Drum_Beat_174.wav", noise (0.3, 2.8, 44100, 9), 44100, 1);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, root, "Lib");
    }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    auto id = [&] (const char* f) { return db->scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + f + "'"); };
    auto attr = [&] (std::int64_t s, const char* key) -> std::optional<double>
    {
        auto st = db->prepare ("SELECT value_num FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2 AND value_state = 'known'");
        st.bind (1, s).bind (2, key);
        return st.step() ? st.optReal (0) : std::nullopt;
    };
    auto source = [&] (std::int64_t s, const char* key) { return db->scalarText ("SELECT COALESCE(MAX(source), '') FROM sample_attributes WHERE sample_id = " + std::to_string (s) + " AND attr_key = '" + key + "'"); };
    auto conflict = [&] (std::int64_t s, const char* key) { return db->scalarInt ("SELECT COALESCE(MAX(has_conflict), 0) FROM sample_attributes WHERE sample_id = " + std::to_string (s) + " AND attr_key = '" + key + "'") == 1; };

    const auto akov = id ("AKOV_Bass_F# (6).wav"), noisy = id ("Noise_Bass_F# (2).wav"), lead = id ("Lead_C#3.wav"), sub = id ("Sub_G_(4).wav");
    // Name and measurement agree: the root note is the measured one, and says so (the octave was
    // never in the name).
    CHECK (attr (akov, "root_note") == 30.0);
    CHECK (source (akov, "root_note") == "dsp");
    CHECK (attr (akov, "pitch_class") == 6.0);
    CHECK_FALSE (conflict (akov, "root_note"));
    // No measurable pitch and no octave in the name: no root note, only the pitch class.
    CHECK_FALSE (attr (noisy, "root_note"));
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = " + std::to_string (noisy) + " AND attr_key = 'root_note'") == 0);
    CHECK (attr (noisy, "pitch_class") == 6.0);
    CHECK (source (noisy, "pitch_class") == "filename");
    // An octave written with the note gives a root note from the name (C3 = MIDI 60 by default).
    CHECK (attr (lead, "root_note") == 61.0);
    CHECK (source (lead, "root_note") == "filename");
    // Name and measurement disagree: no root note is built from the name; the measured one is kept
    // and the disagreement is flagged.
    CHECK (attr (sub, "root_note") == 30.0);
    CHECK (source (sub, "root_note") == "dsp");
    CHECK (conflict (sub, "root_note"));
    CHECK (conflict (sub, "pitch_class"));

    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    auto names = [&] (const std::string& text)
    {
        std::set<std::string> out;
        for (auto& r : e.run (sv::search::parseQueryText (vocab, text).query)) out.insert (r.filename);
        return out;
    };
    // A note search finds the pitch class whether or not an octave is established.
    CHECK (names ("F#") == std::set<std::string> { "AKOV_Bass_F# (6).wav", "Noise_Bass_F# (2).wav", "Sub_G_(4).wav" });
    {
        bool found = false;
        for (auto& r : e.run (sv::search::parseQueryText (vocab, "Noise").query))
            if (r.filename == "Noise_Bass_F# (2).wav") { found = true; CHECK_FALSE (r.rootMidi); CHECK (r.pitchClassOnly == 6); }
        CHECK (found);
    }

    // Your values win: a root note you clear stays cleared (and the pitch class no longer stands in
    // for it); one you set stays set; both through a full rescan.
    lib::clearUserAttribute (*db, noisy, "root_note");
    lib::setUserAttribute (*db, akov, "root_note", 31.0, std::nullopt, false);
    { lib::ScanOptions o; o.threads = 2; o.full = true; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_attributes WHERE sample_id = " + std::to_string (noisy) + " AND attr_key = 'root_note' AND value_state = 'not_applicable'") == 1);
    CHECK (attr (akov, "root_note") == 31.0);
    CHECK (source (akov, "root_note") == "user_override");
    CHECK (names ("F#") == std::set<std::string> { "Sub_G_(4).wav" });
    CHECK (names ("bass G").count ("AKOV_Bass_F# (6).wav") == 1);     // a single letter alone is text, so with a word

    // SV-R33: a type you set decides; the automatic category follows it. "Drum_Beat_174" is a drum
    // loop by name; set as a one-shot, its automatic category is drums, not "Drum loop".
    const auto beat = id ("Drum_Beat_174.wav");
    auto primarySlug = [&] (std::int64_t s) { return db->scalarText ("SELECT COALESCE(MAX(t.slug), '') FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id"
                                                                     " WHERE l.sample_id = " + std::to_string (s) + " AND l.is_primary = 1 AND l.state = 'active' AND t.kind = 'category'"); };
    CHECK (db->scalarText ("SELECT content_type FROM sample_files WHERE id = " + std::to_string (beat)) == "loop");
    CHECK (primarySlug (beat) == "loop.drum");
    lib::setUserContentType (*db, beat, std::string ("one_shot"));
    CHECK (primarySlug (beat) == "drums");
    // A category you cleared stays cleared whatever the type.
    lib::clearUserCategory (*db, beat);
    lib::setUserContentType (*db, beat, std::string ("loop"));
    CHECK (primarySlug (beat).empty());
    CHECK (lib::categoryClearedByUser (*db, beat));
    // The short bass is a bass, never a "Bass loop".
    CHECK (primarySlug (akov) == "bass");
}

// SV-R41 (final cycle): an octave is explicit evidence only from sampler metadata or an octave
// written with the note. Explicit evidence is always recorded and outranks the measured octave; the
// measurement is recorded beside it. A written octave is read in your convention (C3 or C4 = MIDI 60);
// when the measurement matches the other convention's reading exactly, that reading is used (an
// explained difference, not a conflict). Any other disagreement, in pitch class or in octave, is a
// conflict, flagged (Review) and described with each source's value.
TEST_CASE ("Explicit octave evidence is recorded and outranks the measured octave; octave conflicts are detected and described (SV-R41)", "[library][scan][pitch]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    const auto dbFile = dir.path / "lib.sqlite";
    // 46.25 Hz is F#0 with C3 = MIDI 60 (MIDI 30); 92.5 Hz is F#1 (MIDI 42).
    writeWav (root / "Bass_F#0.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);   // written octave, measurement agrees
    writeWav (root / "Bass_F#1.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);   // written in the other convention (C4 = MIDI 60)
    writeWav (root / "Bass_F#3.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);   // three octaves from the measurement: a conflict
    writeWav (root / "Bass_F#.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);    // no octave: measured octave, no conflict
    writeWav (root / "Bass_G#.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1);    // no octave, another pitch class: conflict
    writeWav (root / "Lead_C#3.wav", noise (0.4, 1.0, 44100, 8), 44100, 1);      // written octave, nothing measurable
    WavOptions smpl; smpl.smplRoot = 42;                                           // the sampler data says F#1
    writeWav (root / "Keys_Sampled.wav", sine (46.25, 0.6, 1.0, 44100), 44100, 1, smpl);       // measured an octave lower
    writeWav (root / "Keys_F#1_Sampled.wav", sine (92.5, 0.6, 1.0, 44100), 44100, 1, smpl);   // everything agrees: F#1
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    auto id = [&] (const char* f) { return db->scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + f + "'"); };
    auto rootOf = [&] (std::int64_t s) { return db->scalarInt ("SELECT COALESCE(MAX(CAST(round(value_num) AS INTEGER)), -1) FROM sample_attributes WHERE attr_key = 'root_note' AND sample_id = " + std::to_string (s)); };
    auto sourceOf = [&] (std::int64_t s) { return db->scalarText ("SELECT COALESCE(MAX(source), '') FROM sample_attributes WHERE attr_key = 'root_note' AND sample_id = " + std::to_string (s)); };
    auto conflict = [&] (std::int64_t s) { return db->scalarInt ("SELECT COALESCE(MAX(has_conflict), 0) FROM sample_attributes WHERE attr_key = 'root_note' AND sample_id = " + std::to_string (s)) == 1; };

    const auto f0 = id ("Bass_F#0.wav"), f1 = id ("Bass_F#1.wav"), f3 = id ("Bass_F#3.wav"), f = id ("Bass_F#.wav"), gs = id ("Bass_G#.wav");
    const auto lead = id ("Lead_C#3.wav"), smp = id ("Keys_Sampled.wav"), agree = id ("Keys_F#1_Sampled.wav");
    // Written octave, measurement agrees: the written one, no conflict; both recorded.
    CHECK (rootOf (f0) == 30);
    CHECK (sourceOf (f0) == "filename");
    CHECK_FALSE (conflict (f0));
    REQUIRE (lib::rootNoteEvidence (*db, f0).size() == 2);
    CHECK (lib::rootNoteEvidence (*db, f0)[0].explicitOctave);
    CHECK_FALSE (lib::rootNoteConflictText (*db, f0, false));
    // Written in the other convention: "F#1" is MIDI 30 with C4 = MIDI 60, which the measurement
    // confirms; read so, not a conflict.
    CHECK (rootOf (f1) == 30);
    CHECK (sourceOf (f1) == "filename");
    CHECK_FALSE (conflict (f1));
    CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE superseded_at IS NULL AND subject = 'root_note' AND sample_id = " + std::to_string (f1)
                          + " AND json_extract(evidence_json, '$.convention_note') IS NOT NULL") == 1);
    // Written octave that no convention reconciles with the measurement: the written one is kept
    // (explicit evidence), and the octave conflict is detected; the earlier rule compared pitch
    // classes only, so it was not.
    CHECK (rootOf (f3) == 66);
    CHECK (sourceOf (f3) == "filename");
    CHECK (conflict (f3));
    {
        const auto t = lib::rootNoteConflictText (*db, f3, false);
        REQUIRE (t);
        INFO (*t);
        CHECK (t->find ("the name says F#3 (octave written)") != std::string::npos);
        CHECK (t->find ("the measured pitch is F#0") != std::string::npos);
        CHECK (t->find ("Octaves apart") != std::string::npos);
        CHECK (t->find ("Shown: F#3, from the name") != std::string::npos);
    }
    // No octave in the name: the name's pitch class with the measured octave, once, no conflict.
    CHECK (rootOf (f) == 30);
    CHECK (sourceOf (f) == "dsp");
    CHECK_FALSE (conflict (f));
    CHECK (lib::rootNoteEvidence (*db, f).size() == 1);
    // Another pitch class in the name: the measurement, with the conflict.
    CHECK (rootOf (gs) == 30);
    CHECK (conflict (gs));
    {
        const auto t = lib::rootNoteConflictText (*db, gs, false);
        REQUIRE (t);
        CHECK (t->find ("the name says G# (no octave)") != std::string::npos);
    }
    // Nothing measurable: the written octave in your convention.
    CHECK (rootOf (lead) == 61);
    CHECK_FALSE (conflict (lead));
    // Sampler metadata is explicit and comes first; a measurement an octave away is a conflict.
    CHECK (rootOf (smp) == 42);
    CHECK (sourceOf (smp) == "embedded");
    CHECK (conflict (smp));
    CHECK (rootOf (agree) == 42);
    CHECK_FALSE (conflict (agree));
    // "Reset to automatic" offers the same value as resolution.
    CHECK (lib::automaticAttribute (*db, f3, "root_note")->number == 66.0);
    CHECK (lib::automaticAttribute (*db, smp, "root_note")->source == "embedded");
    // Your value ends the question: no conflict text while it stands.
    lib::setUserAttribute (*db, f3, "root_note", 30.0, std::nullopt, false);
    CHECK_FALSE (lib::rootNoteConflictText (*db, f3, false));
    // With C4 = MIDI 60 as your convention, "F#1" reads as MIDI 30 directly, and "F#0" (MIDI 18 in
    // that convention) is recognised as the other convention's F#0 = MIDI 30.
    { lib::ScanOptions o; o.threads = 2; o.full = true; o.c4IsMiddleC = true; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    CHECK (rootOf (f1) == 30);
    CHECK_FALSE (conflict (f1));
    CHECK (rootOf (f0) == 30);
    CHECK_FALSE (conflict (f0));
}

TEST_CASE ("Storage kind comes from what the system reports and is never assumed internal (SV-R38)", "[platform][storage]")
{
    using sv::platform::StorageFacts;
    auto kind = [] (StorageFacts f) { return sv::platform::classifyStorage (f).kind; };
    CHECK (kind ({}) == "unknown");                                                   // nothing reported
    { StorageFacts f; f.local = false; CHECK (kind (f) == "network"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = true; f.reportedInternal = true; f.protocol = "Apple Fabric"; CHECK (kind (f) == "internal"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.ejectable = true; f.protocol = "USB"; CHECK (kind (f) == "external"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.reportedInternal = false; CHECK (kind (f) == "external"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.protocol = "Thunderbolt"; CHECK (kind (f) == "external"); }
    // A Thunderbolt NVMe enclosure that reports itself as internal, fixed and not ejectable is not
    // the startup disk: not established, so unknown, never internal.
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.reportedInternal = true; f.removable = false; f.ejectable = false; f.protocol = "PCI-Express";
      CHECK (kind (f) == "unknown"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.protocol = "Virtual Interface"; CHECK (kind (f) == "unknown"); }
    // SV-R38 (APFS, final cycle): the built-in storage of an Apple silicon Mac is internal for every
    // container and volume on it, including a second APFS container that "/" is not in.
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.reportedInternal = true; f.protocol = "Apple Fabric"; f.container = "disk5"; f.physicalDisk = "disk0";
      const auto c = sv::platform::classifyStorage (f);
      CHECK (c.kind == "internal");
      CHECK (c.evidence.find ("built-in storage") != std::string::npos);
      CHECK (c.evidence.find ("APFS container: disk5") != std::string::npos); }
    // Any APFS volume whose container's physical store is the startup disk is internal.
    { StorageFacts f; f.local = true; f.onStartupDevice = true; f.reportedInternal = true; f.container = "disk3"; f.physicalDisk = "disk0 (the startup disk)";
      CHECK (kind (f) == "internal"); }
    // A Mac started from an external drive: that drive is external, not internal.
    { StorageFacts f; f.local = true; f.onStartupDevice = true; f.ejectable = true; f.protocol = "USB"; CHECK (kind (f) == "external"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = true; f.protocol = "Thunderbolt"; CHECK (kind (f) == "external"); }
    { StorageFacts f; f.local = true; f.onStartupDevice = true; f.reportedInternal = false; CHECK (kind (f) == "external"); }
    // The evidence says what the system reported.
    { StorageFacts f; f.local = true; f.onStartupDevice = false; f.ejectable = true; f.protocol = "USB";
      const auto c = sv::platform::classifyStorage (f);
      CHECK (c.evidence.find ("ejectable: yes") != std::string::npos);
      CHECK (c.evidence.find ("bus: USB") != std::string::npos); }

    // The real volume: a kind from the allowed set, with evidence; on macOS the startup disk is internal.
    const auto v = sv::platform::volumeForPath (fs::current_path());
    CHECK ((v.storageKind == "internal" || v.storageKind == "external" || v.storageKind == "network" || v.storageKind == "unknown"));
    CHECK_FALSE (v.storageEvidence.empty());
#if defined(__APPLE__)
    CHECK (sv::platform::volumeForPath ("/").storageKind == "internal");
    {
        // The Data volume (the home and temporary folders, firmlinked under "/"), in the startup
        // container: internal, with the physical disk named in the evidence.
        TempDir t;
        const auto d = sv::platform::volumeForPath (t.path);
        INFO (d.storageEvidence);
        CHECK (d.storageKind == "internal");
        CHECK ((d.storageEvidence.find ("physical disk:") != std::string::npos || d.storageEvidence.find ("built-in storage") != std::string::npos));
    }
#endif

    // Registered volumes record it; a volume from an earlier schema starts as unknown, not internal.
    TempDir dir;
    auto db = sv::db::openLibraryDatabase (dir.path / "lib.sqlite");
    fs::create_directories (dir.path / "Lib");
    lib::registerLibrary (*db, dir.path / "Lib", "Lib");
    CHECK (db->scalarText ("SELECT storage_kind FROM volumes") == sv::platform::volumeForPath (dir.path / "Lib").storageKind);
    CHECK_FALSE (db->scalarText ("SELECT COALESCE(storage_evidence, '') FROM volumes").empty());
}

#if defined(__APPLE__)
// SV-R38 (APFS, final cycle): an APFS volume in a container on another device (here a disk image)
// is never internal: containers are compared by their physical disk, not by being APFS.
TEST_CASE ("An APFS volume in a container on another device is not internal (SV-R38, macOS)", "[platform][storage][macos]")
{
    TempDir dir;
    const auto image = dir.path / "apfs.dmg", mount = dir.path / "mnt";
    fs::create_directories (mount);
    REQUIRE (std::system (("hdiutil create -quiet -size 20m -fs APFS -volname SVAPFS -type UDIF \"" + image.string() + "\"").c_str()) == 0);
    REQUIRE (std::system (("hdiutil attach -quiet -nobrowse -mountpoint \"" + mount.string() + "\" \"" + image.string() + "\"").c_str()) == 0);
    struct Detach { fs::path m; ~Detach() { std::system (("hdiutil detach -quiet -force \"" + m.string() + "\"").c_str()); } } detach { mount };
    const auto v = sv::platform::volumeForPath (mount);
    INFO (v.storageEvidence);
    CHECK (v.fsType == "apfs");
    CHECK (v.storageKind != "internal");
    CHECK (v.storageEvidence.find ("APFS container:") != std::string::npos);
    CHECK (v.storageEvidence.find ("(the startup disk)") == std::string::npos);
}
#endif
