// Stream D (D-51, item 1): D's analysis in the integrated app, as suggestions. Through the real scanner and the real
// schema (every migration, 13 at the time of writing) on generated audio files whose ground truth is their parameters.
// Synthetic material only: nothing here is a real-world accuracy measurement.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "TestSupport.h"
#include "Synth.h"
#include "sv/analysis/ml_SuggestionMethods.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/library/SamplePaths.h"
#include "sv/audio_io/PcmReader.h"
#include "Synthetic.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>
#include <map>
#include <string>
#include <vector>

using namespace svtest;
namespace lib = sv::library;
namespace ml = sv::analysis::ml;
namespace syn = sv::test::aidsp;

namespace {

/** The generated library: what each file is, by construction. */
struct Fixture
{
    TempDir dir;
    fs::path root, dbFile;
    Fixture()
    {
        root = dir.path / "Samples";
        dbFile = dir.path / "library.sqlite";
        // A 4-bar drum loop at 174 BPM, trimmed to its length (tempo/0.4.0 snaps it to 174).
        writeWav (root / "Loops" / "Drum_Loop_A.wav", syn::drumLoop (174, 4, 44100, 0, 11u), 44100, 1);
        // A 4-bar drum loop at 140 BPM.
        writeWav (root / "Loops" / "Drum_Loop_B.wav", syn::drumLoop (140, 4, 44100, 1, 12u), 44100, 1);
        // i-iv-V-i in A minor (key/0.3.0 gives A minor); stereo, so the mono mix is used.
        {
            const auto m = syn::progression (9, true, 48000, false);
            std::vector<float> st;
            for (float v : m) { st.push_back (v); st.push_back (v); }
            WavOptions w;
            w.bits = 24;
            writeWav (root / "Loops" / "Chord_Loop_C.wav", st, 48000, 2, w);
        }
        // A saw one-shot on MIDI 45 (A2), 0.6 s (root-note/0.3.0 gives 45).
        writeWav (root / "Shots" / "Bass_Shot_D.wav", syn::additive (syn::midiHz (45), 0.6, 44100, syn::sawAmps (40)), 44100, 1);
        // 61 s of quiet noise: longer than the methods' limit, so no suggestion is made.
        writeWav (root / "Long" / "Field_Recording_E.wav", syn::noise (61.0, 22050, 5u), 22050, 1);
    }
    std::unique_ptr<sv::db::Database> open() const { return sv::db::openLibraryDatabase (dbFile); }
    void registerLibrary() const { auto db = open(); lib::registerLibrary (*db, root, "Samples"); }
};

struct ScanResult { std::int64_t analysed = 0, remeasured = 0, suggestionTotal = 0, suggestionDone = 0; };
ScanResult scan (const fs::path& dbFile, bool suggestions, bool full = false)
{
    lib::ScanOptions o;
    o.threads = 2;
    o.full = full;
    o.suggestions = suggestions;
    o.reason = "test";
    lib::Scanner s (dbFile, o);
    s.start();
    s.wait();
    REQUIRE (s.lastError().empty());
    const auto& p = s.progress();
    CHECK_FALSE (p.suggesting.load());
    return { p.analysed.load(), p.remeasured.load(), p.suggestionTotal.load(), p.suggestionDone.load() };
}

std::int64_t idOf (sv::db::Database& db, const std::string& filename)
{
    auto st = db.prepare ("SELECT id FROM sample_files WHERE filename = ?1");
    st.bind (1, filename);
    REQUIRE (st.step());
    return st.int64 (0);
}

/** Every column of the resolved tables, so any change at all (even a timestamp) is seen. */
std::vector<std::string> resolvedRows (sv::db::Database& db)
{
    std::vector<std::string> out;
    auto a = db.prepare ("SELECT s.filename, a.attr_key, quote(a.value_text), quote(a.value_num), a.value_state, a.source, quote(a.confidence), a.locked,"
                         " a.has_conflict FROM sample_attributes a JOIN sample_files s ON s.id = a.sample_id ORDER BY s.filename, a.attr_key");
    while (a.step())
    {
        std::string row;
        for (int c = 0; c < 9; ++c) row += a.text (c) + "|";
        out.push_back ("attr " + row);
    }
    auto l = db.prepare ("SELECT s.filename, t.slug, l.state, l.source, quote(l.confidence), l.is_primary, l.locked FROM sample_labels l"
                         " JOIN sample_files s ON s.id = l.sample_id JOIN taxonomy t ON t.id = l.taxon_id ORDER BY s.filename, t.slug");
    while (l.step())
    {
        std::string row;
        for (int c = 0; c < 7; ++c) row += l.text (c) + "|";
        out.push_back ("label " + row);
    }
    return out;
}

std::string attributeRow (sv::db::Database& db, std::int64_t id, const std::string& key)
{
    auto a = db.prepare ("SELECT quote(value_text), quote(value_num), value_state, source, quote(confidence), locked, has_conflict, updated_at"
                         " FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2");
    a.bind (1, id).bind (2, key);
    if (! a.step()) return "(none)";
    std::string row;
    for (int c = 0; c < 8; ++c) row += a.text (c) + "|";
    return row;
}

std::int64_t liveSuggestions (sv::db::Database& db, std::int64_t id)
{
    return db.scalarInt ("SELECT count(*) FROM assertions WHERE sample_id = " + std::to_string (id)
                         + " AND superseded_at IS NULL AND subject IN ('bpm_suggestion', 'key_suggestion', 'root_note_suggestion', 'octave_check')");
}

} // namespace

TEST_CASE ("Suggestion methods: the app runs the last accepted versions, and their results name them", "[ai-dsp][suggestions]")
{
    // tempo/0.4.0 (E-112), key/0.3.0 and root-note/0.3.0 (kept by E-116), octave-check/0.2.0.
    CHECK (std::string (ml::suggestionTempoVersion) == "tempo/0.4.0");
    CHECK (std::string (ml::suggestionKeyVersion) == "key/0.3.0");
    CHECK (std::string (ml::suggestionRootNoteVersion) == "root-note/0.3.0");
    CHECK (std::string (ml::suggestionOctaveCheckVersion) == "octave-check/0.2.0");
    for (const auto& st : lib::suggestionStages())
    {
        CHECK (lib::currentSuggestionVersion (st.stage) == st.version);
        CHECK (lib::currentStageVersion (st.stage) == st.version);          // the stage table and the Analysis tab use it
        const auto decode = lib::decodeStages (true);
        CHECK (std::find (decode.begin(), decode.end(), std::string (st.stage)) == decode.end());   // never a Phase 1 decode stage
    }
    CHECK (lib::currentSuggestionVersion ("pitch").empty());

    const auto loop = syn::drumLoop (174, 4, 44100, 0, 11u);
    const auto r = ml::computeSuggestions (loop, 44100, std::nullopt);
    CHECK (r.errors.empty());
    CHECK (r.tempo.method == ml::suggestionTempoVersion);
    CHECK (r.key.method == ml::suggestionKeyVersion);
    CHECK (r.rootNote.method == ml::suggestionRootNoteVersion);
    REQUIRE (r.tempo.gate == "ok");
    CHECK (r.tempo.bpm == Catch::Approx (174.0).margin (0.01));
    CHECK_FALSE (r.measuredPitchOctave.has_value());                       // no measured pitch given: no octave check
    // The same as calling the method directly with its default settings (the suggestion adds nothing).
    const auto direct = ml::estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100);
    CHECK (direct.bpm == r.tempo.bpm);

    const auto tone = syn::additive (syn::midiHz (45), 0.6, 44100, syn::sawAmps (40));
    const auto t = ml::computeSuggestions (tone, 44100, syn::midiHz (45));
    REQUIRE (t.measuredPitchOctave.has_value());
    CHECK (t.measuredPitchOctave->method == ml::suggestionOctaveCheckVersion);
    CHECK (t.measuredPitchOctave->verdict == "consistent");
    CHECK (t.rootNote.rootMidi == 45);
    const auto high = ml::computeSuggestions (tone, 44100, syn::midiHz (57));   // an injected octave error
    CHECK (high.measuredPitchOctave->verdict == "suspect_high");
    CHECK (high.measuredPitchOctave->shiftSemitones == -12);

    // The mono mix: the mean of the channels; non-finite samples count as 0.
    std::vector<float> l { 1.0f, 0.5f, std::numeric_limits<float>::quiet_NaN() }, rr { 0.0f, -0.5f, 1.0f };
    const float* ch[2] = { l.data(), rr.data() };
    std::vector<float> mono;
    ml::appendMonoMix (ch, 2, 3, mono);
    REQUIRE (mono.size() == 3);
    CHECK (mono[0] == 0.5f);
    CHECK (mono[1] == 0.0f);
    CHECK (mono[2] == 0.5f);
    // Empty input: refusals, never an exception.
    const auto none = ml::computeSuggestions ({}, 44100, std::nullopt);
    CHECK (none.errors.empty());
    CHECK (none.tempo.gate == "too_short");
    CHECK (none.key.gate == "too_short");
    CHECK (none.rootNote.gate != "ok");
}

TEST_CASE ("Suggestions in the app: stored with method, raw score and evidence kind; no resolved value changes", "[ai-dsp][suggestions]")
{
    // The same files scanned twice: once without suggestions (Phase 1's scan) and once with them.
    Fixture without, with;
    without.registerLibrary();
    with.registerLibrary();
    scan (without.dbFile, false);
    const auto s = scan (with.dbFile, true);
    auto db0 = without.open();
    auto db = with.open();
    CHECK (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    CHECK (s.suggestionTotal == 5);
    CHECK (s.suggestionDone == 5);

    // Rule 4 and "suggestions only": every resolved attribute and label is the same, column for column.
    CHECK (resolvedRows (*db) == resolvedRows (*db0));
    // Nothing of Stream D in the scan without suggestions.
    CHECK (db0->scalarInt ("SELECT count(*) FROM analysis_stages WHERE stage IN ('tempo', 'key', 'root_note', 'octave_check')") == 0);
    CHECK (lib::outdatedSuggestionCount (*db0) == 5);

    // Every analysed file has the four stages at this build's versions.
    for (const auto& st : lib::suggestionStages())
        CHECK (db->scalarInt (std::string ("SELECT count(*) FROM analysis_stages WHERE stage = '") + st.stage + "' AND version = '" + st.version + "'") == 5);
    CHECK (lib::outdatedSuggestionCount (*db) == 0);

    // Each suggestion: source dsp, producer = method and version, no confidence (no calibrator), raw score and
    // "calibrated": false in its evidence, evidence kind dsp_measurement.
    CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject IN ('bpm_suggestion', 'key_suggestion', 'root_note_suggestion', 'octave_check')"
                          " AND (source <> 'dsp' OR confidence IS NOT NULL OR json_extract(evidence_json, '$.calibrated') <> 0"
                          " OR json_extract(evidence_json, '$.evidence_kind') <> 'dsp_measurement' OR json_extract(evidence_json, '$.suggestion') <> 1"
                          " OR json_extract(evidence_json, '$.method') <> producer OR json_extract(evidence_json, '$.input_hash') NOT LIKE 'xxh3-128:%')") == 0);

    const auto loopA = idOf (*db, "Drum_Loop_A.wav"), loopB = idOf (*db, "Drum_Loop_B.wav"), chords = idOf (*db, "Chord_Loop_C.wav"),
               shot = idOf (*db, "Bass_Shot_D.wav"), longFile = idOf (*db, "Field_Recording_E.wav");
    auto value = [&] (std::int64_t id, const char* subject) -> std::optional<double>
    {
        auto a = db->prepare ("SELECT value_num FROM assertions WHERE sample_id = ?1 AND subject = ?2 AND superseded_at IS NULL");
        a.bind (1, id).bind (2, subject);
        return a.step() ? a.optReal (0) : std::nullopt;
    };
    REQUIRE (value (loopA, "bpm_suggestion"));
    CHECK (*value (loopA, "bpm_suggestion") == Catch::Approx (174.0).margin (0.01));
    REQUIRE (value (loopB, "bpm_suggestion"));
    CHECK (*value (loopB, "bpm_suggestion") == Catch::Approx (140.0).margin (0.5));
    CHECK (db->scalarText ("SELECT producer FROM assertions WHERE subject = 'bpm_suggestion' AND sample_id = " + std::to_string (loopA)) == "tempo/0.4.0");
    CHECK (db->scalarText ("SELECT value_text FROM assertions WHERE subject = 'key_suggestion' AND sample_id = " + std::to_string (chords)) == "A minor");
    CHECK (db->scalarText ("SELECT producer FROM assertions WHERE subject = 'key_suggestion' AND sample_id = " + std::to_string (chords)) == "key/0.3.0");
    REQUIRE (value (shot, "root_note_suggestion"));
    CHECK (*value (shot, "root_note_suggestion") == 45.0);
    CHECK (db->scalarText ("SELECT producer FROM assertions WHERE subject = 'root_note_suggestion' AND sample_id = " + std::to_string (shot)) == "root-note/0.3.0");
    // The drum loop gets no key (a gate refuses), recorded as the stage's detail, not as a value.
    CHECK (db->scalarText ("SELECT detail FROM analysis_stages WHERE stage = 'key' AND sample_id = " + std::to_string (loopA)) != "ok");
    CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'key_suggestion' AND sample_id = " + std::to_string (loopA)) == 0);
    // The octave check judged the pitch Phase 1 measured on the one-shot, and names it.
    if (db->scalarText ("SELECT pitch_gate FROM sample_features WHERE sample_id = " + std::to_string (shot)) == "ok")
    {
        CHECK (db->scalarText ("SELECT state FROM analysis_stages WHERE stage = 'octave_check' AND sample_id = " + std::to_string (shot)) == "complete");
        CHECK (db->scalarText ("SELECT json_extract(evidence_json, '$.details.checked') FROM assertions WHERE subject = 'octave_check' AND sample_id = "
                               + std::to_string (shot)) == db->scalarText ("SELECT algo_version FROM sample_features WHERE sample_id = " + std::to_string (shot)));
    }
    // Longer than 60 s: no suggestion, and the stages say why (never a pass, never a value).
    CHECK (db->scalarInt ("SELECT count(*) FROM analysis_stages WHERE sample_id = " + std::to_string (longFile)
                          + " AND stage IN ('tempo', 'key', 'root_note', 'octave_check') AND state = 'unavailable' AND detail LIKE 'longer than 60 s%'") == 4);
    CHECK (liveSuggestions (*db, longFile) == 0);

    // What the inspector shows: method, raw score, whether it applies to the content type, currency.
    const auto shown = lib::suggestionsFor (*db, loopA);
    REQUIRE (shown.size() == 4);
    CHECK (shown[0].stage == "tempo");
    CHECK (shown[0].method == "tempo/0.4.0");
    CHECK (shown[0].hasValue);
    CHECK (shown[0].current);
    CHECK (shown[0].rawScore.has_value());
    CHECK (shown[0].applies == lib::suggestionApplies ("tempo", db->scalarText ("SELECT content_type FROM sample_files WHERE id = " + std::to_string (loopA))));
    CHECK (shown[1].gate != "ok");
    CHECK_FALSE (shown[1].hasValue);
    const auto stages = lib::stageStatuses (*db, loopA, -1);
    int seen = 0;
    for (const auto& st : stages)
        if (! lib::currentSuggestionVersion (st.stage).empty())
        {
            ++seen;
            INFO (st.stage);
            CHECK (st.version == st.current);
            // The drum loop has no measured pitch, so its octave check is unavailable; the other three ran.
            CHECK (st.state == (st.stage == "octave_check" ? lib::StageState::unavailable : lib::StageState::complete));
        }
    CHECK (seen == 4);
}

TEST_CASE ("Suggestions never overwrite user_confirmed, user_override, locked or rejected values (rule 4)", "[ai-dsp][suggestions]")
{
    Fixture f;
    f.registerLibrary();
    scan (f.dbFile, true);
    std::int64_t loopA = 0, loopB = 0, chords = 0, shot = 0;
    std::int64_t rejectedTaxon = 0;
    std::map<std::string, std::string> before;
    std::vector<std::string> labelsBefore;
    {
        auto db = f.open();
        loopA = idOf (*db, "Drum_Loop_A.wav"); loopB = idOf (*db, "Drum_Loop_B.wav");
        chords = idOf (*db, "Chord_Loop_C.wav"); shot = idOf (*db, "Bass_Shot_D.wav");
        // Each protected value differs from what the analysis suggests for that field.
        // 1. user_confirmed: a tempo you confirmed (87, where the suggestion is 174).
        db->exec ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, confidence, locked, has_conflict, updated_at)"
                  " VALUES (" + std::to_string (loopA) + ", 'bpm', 87.0, 'known', 'user_confirmed', 1.0, 0, 0, '2026-12-01T10:00:00.000Z')"
                  " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = 87.0, value_state = 'known', source = 'user_confirmed', confidence = 1.0,"
                  " updated_at = '2026-12-01T10:00:00.000Z'");
        // 2. user_override: a key you set (C major, where the suggestion is A minor).
        lib::setUserAttribute (*db, chords, "key", std::nullopt, std::string ("C major"), false);
        // 3. locked: an automatic root note you locked (50, where the suggestion is 45).
        db->exec ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, confidence, locked, has_conflict, updated_at)"
                  " VALUES (" + std::to_string (shot) + ", 'root_note', 50.0, 'known', 'dsp', 0.5, 1, 0, '2026-12-01T10:00:00.000Z')"
                  " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = 50.0, value_state = 'known', source = 'dsp', confidence = 0.5, locked = 1,"
                  " updated_at = '2026-12-01T10:00:00.000Z'");
        // 4. rejected: a tempo you cleared ("none, set by you", where the suggestion is 140) and a label you rejected.
        lib::clearUserAttribute (*db, loopB, "bpm");
        rejectedTaxon = db->scalarInt ("SELECT taxon_id FROM sample_labels WHERE sample_id = " + std::to_string (loopB) + " AND state = 'active' LIMIT 1");
        REQUIRE (rejectedTaxon > 0);
        lib::rejectLabel (*db, loopB, rejectedTaxon);
        REQUIRE (liveSuggestions (*db, loopA) > 0);
        REQUIRE (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'key_suggestion' AND superseded_at IS NULL AND sample_id = " + std::to_string (chords)) == 1);
        REQUIRE (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'root_note_suggestion' AND superseded_at IS NULL AND sample_id = " + std::to_string (shot)) == 1);
        REQUIRE (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'bpm_suggestion' AND superseded_at IS NULL AND sample_id = " + std::to_string (loopB)) == 1);
        before["confirmed"] = attributeRow (*db, loopA, "bpm");
        before["override"] = attributeRow (*db, chords, "key");
        before["locked"] = attributeRow (*db, shot, "root_note");
        before["cleared"] = attributeRow (*db, loopB, "bpm");
        labelsBefore = resolvedRows (*db);
        CHECK (before["confirmed"].find ("user_confirmed") != std::string::npos);
        CHECK (before["override"].find ("'C major'") != std::string::npos);
        CHECK (before["locked"].find ("|1|") != std::string::npos);
        CHECK (before["cleared"].find ("not_applicable") != std::string::npos);

        // Every method "changes" (an older version on every stage), so the next scan measures every file again.
        db->exec ("UPDATE analysis_stages SET version = version || '-older' WHERE stage IN ('tempo', 'key', 'root_note', 'octave_check')");
        CHECK (lib::outdatedSuggestionCount (*db) == 5);
    }
    const auto again = scan (f.dbFile, true);
    CHECK (again.suggestionTotal == 5);
    CHECK (again.remeasured == 0);                       // Phase 1's measurements are not redone for a suggestion method
    {
        auto db = f.open();
        // The suggestions were made again (the old ones superseded, never deleted)...
        CHECK (lib::outdatedSuggestionCount (*db) == 0);
        CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'bpm_suggestion' AND superseded_at IS NOT NULL AND sample_id = " + std::to_string (loopA)) == 1);
        CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'bpm_suggestion' AND superseded_at IS NULL AND sample_id = " + std::to_string (loopA)) == 1);
        // ...and each of the four protected values is exactly as it was, timestamp included.
        CHECK (attributeRow (*db, loopA, "bpm") == before["confirmed"]);
        CHECK (attributeRow (*db, chords, "key") == before["override"]);
        CHECK (attributeRow (*db, shot, "root_note") == before["locked"]);
        CHECK (attributeRow (*db, loopB, "bpm") == before["cleared"]);
        CHECK (db->scalarText ("SELECT state FROM sample_labels WHERE sample_id = " + std::to_string (loopB) + " AND taxon_id = " + std::to_string (rejectedTaxon)) == "rejected");
        CHECK (resolvedRows (*db) == labelsBefore);
        // The inspector says that your value is kept.
        const auto shown = lib::suggestionsFor (*db, loopA);
        CHECK (shown[0].fieldSource == "user_confirmed");
        CHECK (lib::suggestionsFor (*db, loopB)[0].fieldCleared);
        CHECK (lib::suggestionsFor (*db, shot)[2].fieldLocked);
    }
    // A full re-analysis (Phase 1's decode pass and resolution, then the suggestions) keeps them too.
    scan (f.dbFile, true, true);
    {
        auto db = f.open();
        CHECK (attributeRow (*db, loopA, "bpm") == before["confirmed"]);
        CHECK (attributeRow (*db, chords, "key") == before["override"]);
        CHECK (attributeRow (*db, shot, "root_note") == before["locked"]);
        CHECK (attributeRow (*db, loopB, "bpm") == before["cleared"]);
        CHECK (db->scalarText ("SELECT state FROM sample_labels WHERE sample_id = " + std::to_string (loopB) + " AND taxon_id = " + std::to_string (rejectedTaxon)) == "rejected");
        CHECK (lib::outdatedSuggestionCount (*db) == 0);
    }
}

TEST_CASE ("Suggestions are measured again only when their method changes or the audio was analysed again", "[ai-dsp][suggestions]")
{
    Fixture f;
    f.registerLibrary();
    scan (f.dbFile, true);
    std::int64_t loopA = 0, shot = 0, assertionsAfterFirst = 0;
    {
        auto db = f.open();
        loopA = idOf (*db, "Drum_Loop_A.wav"); shot = idOf (*db, "Bass_Shot_D.wav");
        assertionsAfterFirst = db->scalarInt ("SELECT count(*) FROM assertions");
    }
    // Nothing changed: nothing is measured again.
    auto s = scan (f.dbFile, true);
    CHECK (s.suggestionTotal == 0);
    CHECK (s.analysed == 0);
    {
        auto db = f.open();
        CHECK (db->scalarInt ("SELECT count(*) FROM assertions") == assertionsAfterFirst);
        // One stage of one file from an older method version: that file only. Phase 1 sees nothing to re-measure.
        db->exec ("UPDATE analysis_stages SET version = 'key/0.2.0' WHERE stage = 'key' AND sample_id = " + std::to_string (shot));
        CHECK (lib::outdatedSuggestionCount (*db) == 1);
        CHECK (lib::outdatedMeasurementCount (*db, false) == 0);
        const auto st = lib::stageStatuses (*db, shot, -1);
        for (const auto& x : st) if (x.stage == "key") CHECK (x.state == lib::StageState::outdated);
    }
    s = scan (f.dbFile, true);
    CHECK (s.suggestionTotal == 1);
    CHECK (s.analysed == 0);
    CHECK (s.remeasured == 0);
    {
        auto db = f.open();
        CHECK (lib::outdatedSuggestionCount (*db) == 0);
        CHECK (db->scalarText ("SELECT version FROM analysis_stages WHERE stage = 'key' AND sample_id = " + std::to_string (shot)) == "key/0.3.0");
    }
    // A scan without the suggestion pass leaves the stages alone.
    {
        auto db = f.open();
        db->exec ("UPDATE analysis_stages SET version = 'tempo/0.2.0' WHERE stage = 'tempo' AND sample_id = " + std::to_string (loopA));
    }
    s = scan (f.dbFile, false);
    CHECK (s.suggestionTotal == 0);
    {
        auto db = f.open();
        CHECK (lib::outdatedSuggestionCount (*db) == 1);
        CHECK (lib::suggestionsFor (*db, loopA)[0].current == false);
    }
    scan (f.dbFile, true);
    // New audio in a file: Phase 1 analyses it again, then its suggestions are made again from the new audio.
    writeWav (f.root / "Loops" / "Drum_Loop_A.wav", syn::drumLoop (160, 4, 44100, 0, 31u), 44100, 1);
    s = scan (f.dbFile, true);
    CHECK (s.analysed == 1);
    CHECK (s.suggestionTotal == 1);
    {
        auto db = f.open();
        auto a = db->prepare ("SELECT value_num FROM assertions WHERE subject = 'bpm_suggestion' AND superseded_at IS NULL AND sample_id = ?1");
        a.bind (1, loopA);
        REQUIRE (a.step());
        CHECK (a.real (0) == Catch::Approx (160.0).margin (0.01));
        CHECK (db->scalarInt ("SELECT count(*) FROM assertions WHERE subject = 'bpm_suggestion' AND superseded_at IS NULL AND sample_id = " + std::to_string (loopA)) == 1);
        CHECK (lib::outdatedSuggestionCount (*db) == 0);
    }
}

TEST_CASE ("Suggestion pass: cancelled part-way leaves consistent data; the next scan completes it", "[ai-dsp][suggestions]")
{
    Fixture f;
    f.registerLibrary();
    scan (f.dbFile, false);
    {
        auto db = f.open();
        std::atomic<bool> cancel { false }, finished { false };
        std::atomic<std::int64_t> total { 0 }, done { 0 };
        lib::SuggestionControl c;
        c.threads = 1;
        c.cancel = &cancel; c.total = &total; c.done = &done;
        // Cancelled as soon as the first file is done (the long one, which needs no reading).
        std::thread watcher ([&] { while (done.load() < 1 && ! finished.load()) std::this_thread::sleep_for (std::chrono::milliseconds (1)); cancel = true; });
        const auto written = lib::runSuggestionPass (*db, c);
        finished = true;
        watcher.join();
        CHECK (total.load() == 5);
        CHECK (written >= 1);
        CHECK (written < 5);
        CHECK (db->checkIntegrity (false).ok);
        // A file has either all four stages or none.
        CHECK (db->scalarInt ("SELECT count(*) FROM (SELECT sample_id, count(*) AS n FROM analysis_stages WHERE stage IN ('tempo', 'key', 'root_note', 'octave_check')"
                              " GROUP BY sample_id) WHERE n <> 4") == 0);
        CHECK (lib::outdatedSuggestionCount (*db) == 5 - written);
    }
    scan (f.dbFile, true);
    auto db = f.open();
    CHECK (lib::outdatedSuggestionCount (*db) == 0);
}

TEST_CASE ("Suggestion content types follow ARCHITECTURE.md section 7", "[ai-dsp][suggestions]")
{
    CHECK (lib::suggestionApplies ("tempo", "loop"));
    CHECK (lib::suggestionApplies ("tempo", "break"));
    CHECK (lib::suggestionApplies ("tempo", "track"));
    CHECK_FALSE (lib::suggestionApplies ("tempo", "one_shot"));
    CHECK (lib::suggestionApplies ("key", "loop"));
    CHECK_FALSE (lib::suggestionApplies ("key", "break"));
    CHECK_FALSE (lib::suggestionApplies ("key", "multisample"));
    CHECK (lib::suggestionApplies ("root_note", "one_shot"));
    CHECK (lib::suggestionApplies ("root_note", "multisample"));
    CHECK_FALSE (lib::suggestionApplies ("root_note", "loop"));
    CHECK (lib::suggestionApplies ("octave_check", "one_shot"));
    for (const auto& st : lib::suggestionStages()) { CHECK (lib::suggestionApplies (st.stage, "unknown")); CHECK (lib::suggestionApplies (st.stage, "")); }
    CHECK_FALSE (lib::suggestionApplies ("pitch", "loop"));
}

namespace {

/** Every stored suggestion and suggestion stage, all columns except timestamps, ordered: what "byte-identical" means. */
std::vector<std::string> storedSuggestions (sv::db::Database& db)
{
    std::vector<std::string> out;
    auto a = db.prepare ("SELECT s.rel_path, a.subject, quote(a.value_text), quote(a.value_num), a.source, quote(a.confidence), a.producer,"
                         " quote(a.evidence_json) FROM assertions a JOIN sample_files s ON s.id = a.sample_id WHERE a.superseded_at IS NULL"
                         " AND a.subject IN ('bpm_suggestion', 'key_suggestion', 'root_note_suggestion', 'octave_check') ORDER BY s.rel_path, a.subject");
    while (a.step())
    {
        std::string row = "assertion";
        for (int c = 0; c < 8; ++c) row += "|" + a.text (c);
        out.push_back (row);
    }
    auto st = db.prepare ("SELECT s.rel_path, a.stage, a.version, a.state, quote(a.detail) FROM analysis_stages a JOIN sample_files s ON s.id = a.sample_id"
                          " WHERE a.stage IN ('tempo', 'key', 'root_note', 'octave_check') ORDER BY s.rel_path, a.stage");
    while (st.step())
    {
        std::string row = "stage";
        for (int c = 0; c < 5; ++c) row += "|" + st.text (c);
        out.push_back (row);
    }
    return out;
}

/** The reference computation, written out independently of the pass: the whole file through C1, the mean of the
    channels, the four public methods called directly with the versions and settings the app uses, then the same
    recording function. Any optimisation of the pass must store exactly what this stores. */
void recordReference (sv::db::Database& db)
{
    struct Item { std::int64_t id = 0; fs::path file; std::optional<double> f0; std::string producer; std::optional<std::int64_t> ms; };
    std::vector<Item> items;
    {
        lib::SamplePaths paths (db);
        auto st = db.prepare ("SELECT s.id, s.duration_ms, CASE WHEN f.pitch_gate = 'ok' THEN f.f0_hz END, COALESCE(f.algo_version, '')"
                              " FROM sample_files s LEFT JOIN sample_features f ON f.sample_id = s.id WHERE s.status = 'analysed' ORDER BY s.id");
        while (st.step())
        {
            Item it;
            it.id = st.int64 (0);
            if (! st.isNull (1)) it.ms = st.int64 (1);
            it.f0 = st.optReal (2);
            it.producer = st.text (3);
            it.file = paths.sample (it.id).path;
            items.push_back (it);
        }
    }
    for (const auto& it : items)
    {
        sv::db::Transaction t (db);
        if (it.ms && *it.ms > 60000) { lib::recordSuggestionsUnavailable (db, it.id, "longer than 60 s: these methods were validated on loops and one-shots only"); t.commit(); continue; }
        auto reader = sv::audio::PcmReader::open (it.file);
        REQUIRE (reader.ok());
        const auto& info = (*reader)->info();
        std::vector<std::vector<float>> ch ((std::size_t) info.channels, std::vector<float> ((std::size_t) info.frames));
        std::vector<float*> ptrs;
        for (auto& c : ch) ptrs.push_back (c.data());
        REQUIRE ((*reader)->read (0, info.frames, ptrs.data()).ok());
        std::vector<float> mono;
        ml::appendMonoMix (ptrs.data(), info.channels, info.frames, mono);
        const auto n = (std::int64_t) mono.size();
        ml::SuggestionResults r;
        ml::TempoSettings ts;
        ts.method = ml::TempoMethod::v040;
        r.tempo = ml::estimateTempo (mono.data(), n, info.sampleRate, ts);
        r.key = ml::detectKey (mono.data(), n, info.sampleRate, ml::KeyProfile::krumhansl, ml::KeyMethod::v030);
        r.rootNote = ml::estimateRootNote (mono.data(), n, info.sampleRate, true, ml::RootNoteMethod::v030);
        if (it.f0 && *it.f0 > 0)
            r.measuredPitchOctave = ml::checkOctave (mono.data(), std::min<std::int64_t> (n, (std::int64_t) std::llround (4.0 * info.sampleRate)), info.sampleRate, *it.f0);
        lib::recordSuggestions (db, it.id, r, info.pcmHash, info.decoder, n, info.sampleRate, it.producer);
        t.commit();
    }
}

void checkIdentical (const fs::path& root, const fs::path& dbFile)
{
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }
    scan (dbFile, true);
    std::vector<std::string> pass;
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        pass = storedSuggestions (*db);
    }
    const auto copy = dbFile.parent_path() / "reference.sqlite";
    fs::copy_file (dbFile, copy, fs::copy_options::overwrite_existing);
    auto ref = sv::db::openLibraryDatabase (copy);
    recordReference (*ref);
    const auto reference = storedSuggestions (*ref);
    REQUIRE (pass.size() == reference.size());
    REQUIRE_FALSE (pass.empty());
    std::size_t differ = 0;
    for (std::size_t i = 0; i < pass.size(); ++i)
        if (pass[i] != reference[i]) { ++differ; UNSCOPED_INFO ("pass:      " << pass[i] << "\nreference: " << reference[i]); }
    CHECK (differ == 0);
}

} // namespace

TEST_CASE ("Suggestion pass stores exactly what the reference computation stores (test fixtures)", "[ai-dsp][suggestions]")
{
    Fixture f;
    checkIdentical (f.root, f.dbFile);
}

TEST_CASE ("Suggestion pass stores exactly what the reference computation stores (the GUI showcase library)", "[ai-dsp][suggestions]")
{
    TempDir t;
    svault::generateShowcase (t.path / "Samples");
    checkIdentical (t.path / "Samples", t.path / "library.sqlite");
}
