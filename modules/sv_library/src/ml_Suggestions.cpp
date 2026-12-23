// Stream D (D-51, item 1): suggestions in the integrated app. See ml_Suggestions.h.
#include "sv/library/ml_Suggestions.h"
#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Json.h"
#include "sv/core/Log.h"
#include "sv/core/ThreadPool.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace sv::library {
namespace ml = analysis::ml;

const std::vector<SuggestionStage>& suggestionStages()
{
    static const std::vector<SuggestionStage> s {
        { "tempo", "bpm_suggestion", ml::suggestionTempoVersion, "Tempo", "bpm" },
        { "key", "key_suggestion", ml::suggestionKeyVersion, "Key", "key" },
        { "root_note", "root_note_suggestion", ml::suggestionRootNoteVersion, "Root note", "root_note" },
        { "octave_check", "octave_check", ml::suggestionOctaveCheckVersion, "Octave check", "root_note" },
    };
    return s;
}

std::string currentSuggestionVersion (std::string_view stage)
{
    for (const auto& s : suggestionStages()) if (stage == s.stage) return s.version;
    return {};
}

namespace {

const char* const subjectList = "('bpm_suggestion', 'key_suggestion', 'root_note_suggestion', 'octave_check')";
const char* const stageList = "('tempo', 'key', 'root_note', 'octave_check')";

/** SQL: true when any suggestion stage of file `s` is missing, failed, at another version, or older than the file's
    last analysis (its audio may have changed). */
std::string outdatedClause()
{
    std::string c;
    for (const auto& st : suggestionStages())
        c += std::string (c.empty() ? "" : " OR ") + "NOT EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = '" + st.stage
             + "' AND a.version = '" + st.version + "' AND a.state <> 'failed' AND a.updated_at >= COALESCE(s.last_analysed_at, ''))";
    return "(" + c + ")";
}

void writeStage (db::Database& db, std::int64_t sampleId, const char* stage, const char* state, const std::string& detail, const std::string& now)
{
    db.prepare ("INSERT INTO analysis_stages (sample_id, stage, version, state, detail, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)"
                " ON CONFLICT (sample_id, stage) DO UPDATE SET version = excluded.version, state = excluded.state,"
                " detail = excluded.detail, updated_at = excluded.updated_at")
        .bind (1, sampleId).bind (2, stage).bind (3, currentSuggestionVersion (stage)).bind (4, state).bind (5, detail).bind (6, now).exec();
}

json::Value num (std::optional<double> v) { return v && std::isfinite (*v) ? json::Value (*v) : json::Value(); }
json::Value num (double v) { return std::isfinite (v) ? json::Value (v) : json::Value(); }

/** "unavailable" for a gate that means the material could not be measured at all; "complete" when the method ran and
    decided (a value, or a refusal such as not_rhythmic). As Phase 1's pitch stage. */
const char* stateForGate (const std::string& gate) { return gate == "too_short" || gate == "silent" ? "unavailable" : "complete"; }

std::string lowerCase (std::string s) { for (auto& ch : s) ch = (char) std::tolower ((unsigned char) ch); return s; }

} // namespace

std::int64_t outdatedSuggestionCount (db::Database& db, std::int64_t libraryId)
{
    auto st = db.prepare ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND (?1 = 0 OR s.library_id = ?1)"
                          " AND s.status = 'analysed' AND s.audio_hash IS NOT NULL AND " + outdatedClause());
    st.bind (1, libraryId);
    return st.step() ? st.int64 (0) : 0;
}

std::vector<std::int64_t> outdatedSuggestionSamples (db::Database& db, const std::vector<std::int64_t>& ids)
{
    std::vector<std::int64_t> out;
    auto st = db.prepare ("SELECT 1 FROM sample_files s WHERE s.id = ?1 AND " + outdatedClause());
    for (auto id : ids) { st.reset(); st.bind (1, id); if (st.step()) out.push_back (id); }
    return out;
}

void recordSuggestions (db::Database& db, std::int64_t sampleId, const ml::SuggestionResults& r, const std::string& pcmHash,
                        const std::string& decoder, std::int64_t framesAnalysed, double sampleRate, const std::string& measuredPitchProducer)
{
    const auto now = nowIso();
    db.prepare (std::string ("UPDATE assertions SET superseded_at = ?2 WHERE sample_id = ?1 AND superseded_at IS NULL AND subject IN ") + subjectList)
        .bind (1, sampleId).bind (2, now).exec();
    auto evidence = [&] (const char* method, const std::string& gate, std::optional<double> raw)
    {
        // ARCHITECTURE.md section 9: method, gate, raw score, not calibrated, what was analysed.
        json::Value e = json::Value::object();
        e.set ("method", method);
        e.set ("gate", gate);
        e.set ("raw_score", num (raw));
        e.set ("calibrated", false);
        e.set ("evidence_kind", "dsp_measurement");
        e.set ("suggestion", true);
        e.set ("input_hash", pcmHash);
        e.set ("decoder", decoder);
        json::Value in = json::Value::object();
        in.set ("mix", "mean of the channels");
        in.set ("frames", framesAnalysed);
        in.set ("sample_rate", sampleRate);
        in.set ("max_seconds", ml::suggestionMaxSeconds);
        e.set ("input", std::move (in));
        return e;
    };
    auto insert = [&] (const char* subject, std::optional<double> number, std::optional<std::string> text, const std::string& producer, const json::Value& ev)
    {
        db.prepare ("INSERT INTO assertions (sample_id, subject, value_text, value_num, source, confidence, producer, evidence_json, created_at)"
                    " VALUES (?1, ?2, ?3, ?4, 'dsp', NULL, ?5, ?6, ?7)")
            .bind (1, sampleId).bind (2, subject).bindOpt (3, text).bindOpt (4, number).bind (5, producer).bind (6, json::write (ev)).bind (7, now).exec();
    };
    auto failed = [&] (const char* stage) -> bool
    {
        const auto it = r.errors.find (stage);
        if (it == r.errors.end()) return false;
        writeStage (db, sampleId, stage, "failed", "error: " + it->second, now);
        return true;
    };

    // Tempo.
    if (! failed ("tempo"))
    {
        const auto& t = r.tempo;
        writeStage (db, sampleId, "tempo", stateForGate (t.gate), t.gate, now);
        if (t.gate == "ok" && t.bpm)
        {
            auto e = evidence (t.method.c_str(), t.gate, t.score);
            json::Value d = json::Value::object();
            d.set ("snapped", t.snapped); d.set ("loop_beats", t.loopBeats); d.set ("unsnapped_bpm", num (t.unsnappedBpm));
            d.set ("family_score", num (t.familyScore)); d.set ("seam_correlation", num (t.seamCorrelation)); d.set ("onsets", t.onsets);
            d.set ("half_beat", t.halfBeat); d.set ("loop_evidence", t.loopEvidence); d.set ("sparse_loop", t.sparseLoop);
            d.set ("gate_bpm", num (t.gateBpm)); d.set ("preferred_lo", 88.0);
            json::Value cands = json::Value::array();
            for (const auto& c : t.candidates) { json::Value o = json::Value::array(); o.push (num (c.bpm)); o.push (num (c.salience)); cands.push (std::move (o)); }
            d.set ("candidates", std::move (cands));
            e.set ("details", std::move (d));
            insert ("bpm_suggestion", *t.bpm, std::nullopt, t.method, e);
        }
    }
    // Key.
    if (! failed ("key"))
    {
        const auto& k = r.key;
        writeStage (db, sampleId, "key", stateForGate (k.gate), k.gate, now);
        if (k.gate == "ok" && k.tonic && k.minor)
        {
            auto e = evidence (k.method.c_str(), k.gate, k.score);
            json::Value d = json::Value::object();
            d.set ("margin", num (k.margin)); d.set ("tuning_cents", num (k.tuningCents)); d.set ("harmonic_ratio", num (k.harmonicRatio));
            d.set ("harmonic_change", num (k.harmonicChange)); d.set ("tonic_evidence", k.tonicEvidence); d.set ("profile", "krumhansl");
            json::Value cands = json::Value::array();
            static const char* const pcs[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            for (const auto& c : k.candidates)
            {
                json::Value o = json::Value::array();
                o.push (std::string (pcs[((c.tonic % 12) + 12) % 12]) + (c.minor ? " minor" : " major"));
                o.push (num (c.r));
                cands.push (std::move (o));
            }
            d.set ("candidates", std::move (cands));
            e.set ("details", std::move (d));
            insert ("key_suggestion", std::nullopt, k.name(), k.method, e);
        }
    }
    // Root note (with the pitch track, polyphony and octave checks it runs inside).
    if (! failed ("root_note"))
    {
        const auto& n = r.rootNote;
        writeStage (db, sampleId, "root_note", stateForGate (n.gate), n.gate, now);
        if ((n.gate == "ok" && n.rootMidi) || (n.gate == "octave_ambiguous" && n.pitchClass))
        {
            auto e = evidence (n.method.c_str(), n.gate, n.score);
            json::Value d = json::Value::object();
            d.set ("cents", num (n.cents)); d.set ("settled_hz", num (n.settledHz)); d.set ("glide_cents", num (n.glideCents));
            d.set ("pitch_class", n.pitchClass ? json::Value (*n.pitchClass) : json::Value());
            d.set ("octave_corrected", n.octaveCorrected);
            if (n.octave) { d.set ("octave_check", n.octave->verdict); d.set ("octave_check_method", n.octave->method); }
            if (n.poly) { d.set ("polyphony", n.poly->verdict); d.set ("polyphony_method", n.poly->method); }
            d.set ("pitch_track_method", ml::pitchTrackVersion);
            e.set ("details", std::move (d));
            insert ("root_note_suggestion", n.gate == "ok" ? std::optional<double> ((double) *n.rootMidi) : std::nullopt, std::nullopt, n.method, e);
        }
    }
    // The octave check of the pitch the app already measured.
    if (! failed ("octave_check"))
    {
        if (! r.measuredPitchOctave) writeStage (db, sampleId, "octave_check", "unavailable", "no measured pitch to check", now);
        else
        {
            const auto& o = *r.measuredPitchOctave;
            writeStage (db, sampleId, "octave_check", o.verdict == "no_partials" ? "unavailable" : "complete", o.verdict, now);
            if (o.verdict != "no_partials")
            {
                auto e = evidence (o.method.c_str(), o.verdict, o.explained);
                json::Value d = json::Value::object();
                d.set ("checked", measuredPitchProducer.empty() ? std::string ("the measured pitch") : measuredPitchProducer);
                d.set ("sub_ratio", num (o.subRatio)); d.set ("odd_ratio", num (o.oddRatio)); d.set ("explained", num (o.explained));
                d.set ("explained_half", num (o.explainedHalf)); d.set ("explained_double", num (o.explainedDouble));
                d.set ("sub_octave_db", num (o.subOctaveDb)); d.set ("octave_stack", o.octaveStack); d.set ("partials", o.partials);
                e.set ("details", std::move (d));
                insert ("octave_check", o.shiftSemitones ? std::optional<double> ((double) *o.shiftSemitones) : std::nullopt, o.verdict, o.method, e);
            }
        }
    }
}

void recordSuggestionsUnavailable (db::Database& db, std::int64_t sampleId, const std::string& reason)
{
    const auto now = nowIso();
    db.prepare (std::string ("UPDATE assertions SET superseded_at = ?2 WHERE sample_id = ?1 AND superseded_at IS NULL AND subject IN ") + subjectList)
        .bind (1, sampleId).bind (2, now).exec();
    for (const auto& st : suggestionStages()) writeStage (db, sampleId, st.stage, "unavailable", reason, now);
}

bool suggestionApplies (std::string_view stage, std::string_view type)
{
    if (type.empty() || type == "unknown") return true;
    const bool oneShot = type == "one_shot" || type == "multisample";
    if (stage == "tempo") return ! oneShot;                      // loops, breaks and music
    if (stage == "key") return ! oneShot && type != "break";     // tonal material: loops and music, not drum breaks
    if (stage == "root_note" || stage == "octave_check") return oneShot;
    return false;
}

std::vector<Suggestion> suggestionsFor (db::Database& db, std::int64_t sampleId)
{
    std::vector<Suggestion> out;
    std::string type, lastAnalysed;
    {
        auto f = db.prepare ("SELECT COALESCE(content_type_user, content_type, ''), COALESCE(last_analysed_at, '') FROM sample_files WHERE id = ?1");
        f.bind (1, sampleId);
        if (! f.step()) return out;
        type = f.text (0); lastAnalysed = f.text (1);
    }
    struct StageRow { std::string version, state, detail, updated; };
    std::map<std::string, StageRow> stages;
    {
        auto s = db.prepare (std::string ("SELECT stage, version, state, COALESCE(detail, ''), updated_at FROM analysis_stages WHERE sample_id = ?1 AND stage IN ") + stageList);
        s.bind (1, sampleId);
        while (s.step()) stages[s.text (0)] = { s.text (1), s.text (2), s.text (3), s.text (4) };
    }
    struct Field { std::string source; bool locked = false, cleared = false; };
    std::map<std::string, Field> fields;
    {
        auto a = db.prepare ("SELECT attr_key, source, locked, value_state FROM sample_attributes WHERE sample_id = ?1 AND attr_key IN ('bpm', 'key', 'root_note')");
        a.bind (1, sampleId);
        while (a.step())
            fields[a.text (0)] = { a.text (1), a.int32 (2) == 1, a.text (3) == "not_applicable" && (a.text (1) == "user_override" || a.text (1) == "user_confirmed") };
    }
    for (const auto& st : suggestionStages())
    {
        Suggestion g;
        g.stage = st.stage; g.label = st.label; g.field = st.field;
        g.applies = suggestionApplies (st.stage, type);
        if (auto f = fields.find (st.field); f != fields.end()) { g.fieldSource = f->second.source; g.fieldLocked = f->second.locked; g.fieldCleared = f->second.cleared; }
        if (auto it = stages.find (st.stage); it != stages.end())
        {
            g.method = it->second.version;
            g.state = it->second.state;
            g.gate = it->second.state == "failed" ? std::string() : it->second.detail;
            g.current = it->second.version == st.version && it->second.state != "failed" && it->second.updated >= lastAnalysed;
        }
        auto a = db.prepare ("SELECT value_num, value_text, json_extract(evidence_json, '$.raw_score'), json_extract(evidence_json, '$.details.pitch_class'),"
                             " producer FROM assertions WHERE sample_id = ?1 AND subject = ?2 AND superseded_at IS NULL ORDER BY id DESC LIMIT 1");
        a.bind (1, sampleId).bind (2, st.subject);
        if (a.step() && ! g.state.empty() && g.state != "failed" && a.text (4) == g.method)
        {
            g.number = a.optReal (0);
            g.text = a.optText (1);
            g.rawScore = a.optReal (2);
            if (! a.isNull (3)) g.pitchClass = (int) std::lround (a.real (3));
            g.hasValue = g.number.has_value() || g.text.has_value() || g.pitchClass.has_value();
        }
        out.push_back (std::move (g));
    }
    // The octave check names the pitch it judged.
    for (auto& g : out)
        if (g.stage == std::string ("octave_check") && g.hasValue)
        {
            auto f = db.prepare ("SELECT f0_hz FROM sample_features WHERE sample_id = ?1 AND pitch_gate = 'ok'");
            f.bind (1, sampleId);
            if (f.step()) g.checkedHz = f.optReal (0);
        }
    return out;
}

// ---- the pass -----------------------------------------------------------------------------------------------------

namespace {

struct Job
{
    std::int64_t sampleId = 0;
    std::filesystem::path file;
    std::string audioHashHex;                  // what the scan recorded (lower-case hex)
    std::optional<double> measuredF0;          // Phase 1's pitch, when its gate is ok
    std::string measuredProducer;              // the features version that measured it
};

struct Outcome
{
    enum class Kind { analysed, skipped, cancelled } kind = Kind::skipped;
    std::int64_t sampleId = 0;
    std::string reason;                        // skipped: why (an error code, or the audio changed)
    ml::SuggestionResults results;
    std::string pcmHash, decoder, measuredProducer;
    std::int64_t frames = 0;
    double rate = 0;
};

Outcome analyse (const Job& job, double maxSeconds)
{
    Outcome o;
    o.sampleId = job.sampleId;
    o.measuredProducer = job.measuredProducer;
    auto reader = audio::PcmReader::open (job.file);
    if (! reader) { o.reason = reader.error().code; return o; }
    const auto& info = (*reader)->info();
    if (lowerCase (std::string (contracts::hashHexOf (info.pcmHash))) != job.audioHashHex) { o.reason = "audio_changed"; return o; }
    const std::int64_t limit = (std::int64_t) std::llround (maxSeconds * info.sampleRate);
    if (info.frames > limit) { o.reason = "too_long"; return o; }   // the recorded duration said otherwise; checked again here
    const int ch = std::max (1, info.channels);
    constexpr std::int64_t block = 1 << 16;
    std::vector<std::vector<float>> buffers ((std::size_t) ch, std::vector<float> ((std::size_t) block));
    std::vector<float*> ptrs;
    for (auto& b : buffers) ptrs.push_back (b.data());
    std::vector<float> mono;
    mono.reserve ((std::size_t) info.frames);
    for (std::int64_t pos = 0; pos < info.frames;)
    {
        auto got = (*reader)->read (pos, std::min (block, info.frames - pos), ptrs.data());
        if (! got) { o.reason = got.error().code; return o; }
        if (*got <= 0) break;
        ml::appendMonoMix (ptrs.data(), ch, *got, mono);
        pos += *got;
    }
    o.results = ml::computeSuggestions (mono, info.sampleRate, job.measuredF0);
    o.pcmHash = info.pcmHash;
    o.decoder = info.decoder;
    o.frames = (std::int64_t) mono.size();
    o.rate = info.sampleRate;
    o.kind = Outcome::Kind::analysed;
    return o;
}

std::string tooLongReason (double maxSeconds)
{
    return "longer than " + std::to_string ((int) maxSeconds) + " s: these methods were validated on loops and one-shots only";
}

} // namespace

std::int64_t runSuggestionPass (db::Database& db, const SuggestionControl& c)
{
    const auto cancelled = [&c] { return c.cancel && c.cancel->load(); };
    std::set<std::int64_t> libs;
    for (const auto& l : listLibraries (db))                 // the disk is asked here, outside any transaction
        if (l.enabled && l.online && (c.libraryId == 0 || l.id == c.libraryId)) libs.insert (l.id);
    if (c.total) *c.total = 0;
    if (c.done) *c.done = 0;
    if (libs.empty() || cancelled()) return 0;

    struct Row { std::int64_t id = 0, library = 0; std::optional<std::int64_t> durationMs; std::string hash; std::optional<double> f0; std::string producer; };
    std::vector<Row> rows;
    {
        auto st = db.prepare ("SELECT s.id, s.library_id, s.duration_ms, lower(hex(s.audio_hash)), CASE WHEN f.pitch_gate = 'ok' THEN f.f0_hz END,"
                              " COALESCE(f.algo_version, '')"
                              " FROM sample_files s JOIN libraries l ON l.id = s.library_id LEFT JOIN sample_features f ON f.sample_id = s.id"
                              " WHERE l.enabled = 1 AND (?1 = 0 OR s.library_id = ?1) AND s.status = 'analysed' AND s.audio_hash IS NOT NULL AND "
                              + outdatedClause() + " ORDER BY s.id");
        st.bind (1, c.libraryId);
        while (st.step())
        {
            if (! libs.count (st.int64 (1))) continue;
            if (c.onlySamples && ! c.onlySamples->count (st.int64 (0))) continue;   // Stream A hook (D-11 option b)
            Row r;
            r.id = st.int64 (0); r.library = st.int64 (1);
            if (! st.isNull (2)) r.durationMs = st.int64 (2);
            r.hash = st.text (3);
            r.f0 = st.optReal (4);
            r.producer = st.text (5);
            rows.push_back (std::move (r));
        }
    }
    if (c.total) *c.total = (std::int64_t) rows.size();
    if (rows.empty()) return 0;

    // Paths from the database only (SV-R44: through Finder aliases and folder links).
    std::vector<Job> jobs;
    std::vector<std::int64_t> tooLong;
    std::int64_t done = 0, written = 0;
    {
        SamplePaths paths (db);
        for (const auto& r : rows)
        {
            if (r.durationMs && (double) *r.durationMs > c.maxSeconds * 1000.0) { tooLong.push_back (r.id); continue; }
            const auto p = paths.sample (r.id);
            if (! p.available()) { ++done; continue; }        // left for a scan that can reach it
            jobs.push_back ({ r.id, p.path, r.hash, r.f0, r.producer });
        }
    }
    const auto longReason = tooLongReason (c.maxSeconds);
    for (std::size_t from = 0; from < tooLong.size(); from += 16)
    {
        db::Transaction t (db);
        for (std::size_t i = from; i < std::min (tooLong.size(), from + 16); ++i) { recordSuggestionsUnavailable (db, tooLong[i], longReason); ++written; ++done; }
        t.commit();
        if (c.done) *c.done = done;
    }
    if (jobs.empty() || cancelled()) return written;

    std::mutex rm;
    std::condition_variable rcv;
    std::deque<Outcome> results;
    std::size_t produced = 0, submitted = 0;
    bool feederDone = false;
    {
        ThreadPool pool (c.threads ? c.threads : ThreadPool::defaultThreadCount());
        std::atomic<bool> stop { false };                     // set when this block is left by an exception (SV-ENG-012)
        auto ended = [&] { return cancelled() || stop; };
        std::thread feeder ([&]
        {
            for (const auto& job : jobs)
            {
                if (ended()) break;
                { std::lock_guard<std::mutex> l (rm); ++submitted; }
                pool.submit ([&, job]
                {
                    while (c.pause && c.pause->load() && ! ended()) std::this_thread::sleep_for (std::chrono::milliseconds (50));
                    // SV-R26: at most the scanner's worker limit of files are worked on at once.
                    bool entered = false;
                    while (c.activeWorkers && ! ended())
                    {
                        int n = c.activeWorkers->load();
                        const int limit = c.workerLimit ? std::max (1, c.workerLimit->load()) : 1 << 20;
                        if (n < limit && c.activeWorkers->compare_exchange_weak (n, n + 1)) { entered = true; break; }
                        std::this_thread::sleep_for (std::chrono::milliseconds (5));
                    }
                    Outcome o;
                    o.sampleId = job.sampleId;
                    if (ended()) o.kind = Outcome::Kind::cancelled;
                    else
                    {
                        try { o = analyse (job, c.maxSeconds); }
                        catch (const std::exception& e) { o.kind = Outcome::Kind::skipped; o.reason = std::string ("exception: ") + e.what(); }
                    }
                    if (entered) c.activeWorkers->fetch_sub (1);
                    std::lock_guard<std::mutex> l (rm);
                    results.push_back (std::move (o));
                    ++produced;
                    rcv.notify_one();
                }, 64);
            }
            std::lock_guard<std::mutex> l (rm);
            feederDone = true;
            rcv.notify_one();
        });
        const FeederGuard guard (feeder, pool, stop);
        std::size_t handled = 0;
        for (;;)
        {
            std::deque<Outcome> batch;
            bool finished = false;
            {
                std::unique_lock<std::mutex> l (rm);
                rcv.wait_for (l, std::chrono::milliseconds (200), [&] { return results.size() >= 16 || (feederDone && produced == submitted); });
                batch.swap (results);
                finished = feederDone && produced == submitted && handled + batch.size() == submitted;
            }
            // Short write transactions (at most 16 files) with no file access inside (SV-R03, SV-R26).
            for (std::size_t from = 0; from < batch.size(); from += 16)
            {
                db::Transaction t (db);
                for (std::size_t i = from; i < std::min (batch.size(), from + 16); ++i)
                {
                    auto& o = batch[i];
                    ++handled;
                    if (o.kind == Outcome::Kind::cancelled) continue;
                    ++done;
                    if (o.kind == Outcome::Kind::skipped)
                    {
                        if (o.reason == "too_long") { recordSuggestionsUnavailable (db, o.sampleId, longReason); ++written; }
                        else log::warning ("suggestions: sample " + std::to_string (o.sampleId) + " left for a later scan (" + o.reason + ")");
                        continue;
                    }
                    recordSuggestions (db, o.sampleId, o.results, o.pcmHash, o.decoder, o.frames, o.rate, o.measuredProducer);
                    ++written;
                }
                t.commit();
                if (c.done) *c.done = done;
            }
            if (finished) break;
        }
        feeder.join();
        pool.waitIdle();
    }
    return written;
}

} // namespace sv::library
