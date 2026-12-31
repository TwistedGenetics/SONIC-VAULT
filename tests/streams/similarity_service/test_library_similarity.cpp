// sv_similarity_service (Stream E, session of 15 December 2026): duplicates and Find Similar Sounds end to end,
// through the real schema (sv_db creates and migrates the library database), the real scanner and contract C1's
// reader, on WAV files written by the tests' own writer (generated sounds, never recordings). Checks the C2-style
// identity of the stored vectors, the six classifications' wording for duplicates (D-43), that your pair
// decisions win and persist (D-46's rule: keyed by decoded audio, ended never edited or deleted), incremental
// indexing on rescans, restarts, a lost cache, and that no library file changes (CLAUDE.md rule 1).
// Generated audio only: nothing here measures accuracy on real libraries.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity/Fingerprint.h"
#include "sv/similarity/PitchInvariant.h"
#include "sv/similarity/SpectralSummary.h"
#include "sv/similarity_service/LibrarySimilarity.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
namespace svc = sv::similarity::service;
using sv::similarity::Classification;
using sv::similarity::PairDecision;
using namespace std::chrono_literals;

namespace {

constexpr int rate = 44100;

std::vector<float> envelope (std::vector<float> x, int sr, double attack, double decay)
{
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr;
        x[i] = (float) ((double) x[i] * std::min (1.0, t / attack) * std::exp (-t / decay));
    }
    return x;
}

std::vector<float> saws (std::initializer_list<double> hz, double seconds, double amplitude)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> v (n, 0.0f);
    int k = 0;
    for (double f : hz)
    {
        for (std::size_t i = 0; i < n; ++i)
            v[i] += (float) (amplitude * (2.0 * std::fmod (0.13 * k + f * (double) i / rate, 1.0) - 1.0));
        ++k;
    }
    return v;
}

std::vector<float> reese() { return envelope (saws ({ 55.0, 55.37, 110.2 }, 1.6, 0.3), rate, 0.01, 1.2); }
std::vector<float> scaled (std::vector<float> x, double g) { for (auto& v : x) v = (float) ((double) v * g); return x; }

std::vector<float> kick()
{
    std::vector<float> v ((std::size_t) (0.5 * rate));
    double ph = 0.0;
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double) i / rate;
        ph += 2.0 * svtest::pi * (45.0 + 110.0 * std::exp (-t / 0.03)) / rate;
        v[i] = (float) (0.9 * std::sin (ph) * std::exp (-t / 0.15));
    }
    return v;
}

std::vector<float> hat (unsigned seed) { return envelope (svtest::noise (0.6, 0.15, rate, seed), rate, 0.001, 0.03); }

std::vector<float> pad()
{
    std::vector<float> v ((std::size_t) (2.0 * rate));
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double) i / rate;
        v[i] = (float) (0.2 * (std::sin (2 * svtest::pi * 220.0 * t) + 0.6 * std::sin (2 * svtest::pi * 330.0 * t) + 0.4 * std::sin (2 * svtest::pi * 441.0 * t))
                        * std::min (1.0, t / 0.6));
    }
    return v;
}

std::vector<float> resampled48k (const std::vector<float>& x)
{
    const std::vector<double> d (x.begin(), x.end());
    const auto y = sv::similarity::resamplePoly (d, 160, 147);
    return std::vector<float> (y.begin(), y.end());
}

sv::Hash128 fileHash (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const auto s = ss.str();
    return sv::xxh3_128 (s.data(), s.size());
}

std::map<std::string, sv::Hash128> hashAll (const fs::path& root)
{
    std::map<std::string, sv::Hash128> out;
    for (const auto& e : fs::recursive_directory_iterator (root))
        if (e.is_regular_file())
            out[e.path().string()] = fileHash (e.path());
    return out;
}

void scan (const fs::path& dbFile)
{
    sv::library::ScanOptions o;
    o.threads = 2;
    o.reason = "similarity service test";
    sv::library::Scanner s (dbFile, o);
    s.start();
    s.wait();
    REQUIRE (s.lastError().empty());
}

std::int64_t idOf (sv::db::Database& db, const std::string& filename)
{
    auto q = db.prepare ("SELECT id FROM sample_files WHERE filename = ?");
    q.bind (1, filename);
    REQUIRE (q.step());
    return q.int64 (0);
}

std::int64_t count (sv::db::Database& db, const std::string& sql) { return db.scalarInt (sql); }

/** The members of the near groups, as sets of sample ids. */
std::vector<std::set<std::int64_t>> nearGroups (sv::db::Database& db)
{
    std::map<std::int64_t, std::set<std::int64_t>> g;
    auto q = db.prepare ("SELECT m.group_id, m.sample_id FROM duplicate_members m JOIN duplicate_groups g ON g.id = m.group_id WHERE g.kind = 'near'");
    while (q.step())
        g[q.int64 (0)].insert (q.int64 (1));
    std::vector<std::set<std::int64_t>> out;
    for (auto& [id, s] : g)
        out.push_back (s);
    return out;
}

bool grouped (sv::db::Database& db, std::int64_t a, std::int64_t b)
{
    for (const auto& s : nearGroups (db))
        if (s.count (a) && s.count (b))
            return true;
    return false;
}

const svc::DuplicateEntry* entryFor (const svc::DuplicateResult& r, std::int64_t sampleId)
{
    for (const auto& e : r.entries)
        if (e.sampleId == sampleId)
            return &e;
    return nullptr;
}

struct Library
{
    svtest::TempDir t;
    fs::path root = t.path / "Samples", dbFile = t.path / "data" / "library.sqlite", cache = t.path / "cache" / "similarity-cache.sqlite";
    svc::Options options() const
    {
        svc::Options o;
        o.database = dbFile;
        o.cache = cache;
        o.experimentalNearDuplicates = true;   // off by default since D-58: these cases test what the switch turns on
        return o;
    }
};

void writeLibrary (const Library& L)
{
    const auto r = reese();
    svtest::writeWav (L.root / "Bass" / "Reese_A.wav", r, rate, 1);
    fs::copy_file (L.root / "Bass" / "Reese_A.wav", L.root / "Bass" / "Reese_A copy.wav");
    svtest::WavOptions tagged;
    tagged.smplRoot = 33;
    svtest::writeWav (L.root / "Bass" / "Reese_A tagged.wav", r, rate, 1, tagged);          // other bytes, the same audio
    svtest::writeWav (L.root / "Bass" / "Reese_A -6dB.wav", scaled (r, 0.5), rate, 1);       // near duplicate: gain
    svtest::writeWav (L.root / "Bass" / "Reese_A 48k.wav", resampled48k (r), 48000, 1);      // near duplicate: sample-rate conversion
    svtest::writeWav (L.root / "Drums" / "Kick.wav", kick(), rate, 1);
    svtest::writeWav (L.root / "Drums" / "Hat.wav", hat (7), rate, 1);
    svtest::writeWav (L.root / "Keys" / "Chord.wav", envelope (saws ({ 261.63, 329.63, 392.0 }, 1.2, 0.2), rate, 0.005, 0.5), rate, 1);
    svtest::writeWav (L.root / "Keys" / "Pad.wav", pad(), rate, 1);
    svtest::writeWav (L.root / "Misc" / "Silence.wav", svtest::silence (0.5, rate), rate, 1);
}

} // namespace

TEST_CASE ("similarity service: duplicates and Find Similar Sounds end to end on the real schema", "[similarity][integration][service]")
{
    Library L;
    writeLibrary (L);
    const auto before = hashAll (L.root);
    {
        auto db = sv::db::openLibraryDatabase (L.dbFile);
        REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
        REQUIRE (sv::db::schemaVersion (*db) >= 13);
        sv::library::registerLibrary (*db, L.root, "Samples");
    }
    scan (L.dbFile);
    auto db = sv::db::openLibraryDatabase (L.dbFile);
    const auto distinct = count (*db, "SELECT count(DISTINCT audio_hash) FROM sample_files WHERE status = 'analysed' AND audio_hash IS NOT NULL");
    REQUIRE (distinct == 8);   // the Reese, its copy and its tagged copy share one decoded audio
    const auto nonSilent = distinct - 1;

    auto service = std::make_unique<svc::LibrarySimilarity> (L.options());
    service->requestUpdate();
    REQUIRE (service->waitIdle (180s));
    auto st = service->status();
    INFO (st.lastError);
    CHECK (st.lastError.empty());
    CHECK (st.state == svc::Status::State::idle);
    CHECK (st.indexed == nonSilent);
    CHECK (st.notIndexed == 1);           // the silent file, with its reason
    CHECK (st.unreadable == 0);
    const auto computedFirst = st.done;
    CHECK (computedFirst == distinct);

    // C2-style identity of the stored vectors: one row per decoded audio and method, the PCM hash of an analysed
    // sample, the decoder that produced the frames, the whole source (segment -1), float16 values; no embeddings
    // (no verified model exists, D-13).
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors") == 2 * nonSilent);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors WHERE mode = 'spectral' AND algo_version = 'fp-summary/0.1-proto' AND length(vector) = 132") == nonSilent);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors WHERE mode = 'pitch_invariant' AND algo_version = 'pitch-invariant-summary/0.1-proto' AND length(vector) = 320") == nonSilent);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors f WHERE sample_id IS NULL AND segment = -1 AND decoder LIKE 'dr_wav%'"
                       " AND EXISTS (SELECT 1 FROM sample_files s WHERE s.audio_hash = f.audio_hash AND s.status = 'analysed')") == 2 * nonSilent);
    CHECK (count (*db, "SELECT count(*) FROM feature_vector_samples") == 2 * (nonSilent + 2));   // the Reese's two copies share its rows
    CHECK (count (*db, "SELECT count(*) FROM embeddings") == 0);

    const auto A = idOf (*db, "Reese_A.wav"), copy = idOf (*db, "Reese_A copy.wav"), tagged = idOf (*db, "Reese_A tagged.wav");
    const auto gain = idOf (*db, "Reese_A -6dB.wav"), r48 = idOf (*db, "Reese_A 48k.wav"), kickId = idOf (*db, "Kick.wav");
    const auto silence = idOf (*db, "Silence.wav");
    const auto aRep = std::min ({ A, copy, tagged });   // the first sample of the Reese's decoded audio stands for it

    // Duplicates of the Reese: "Identical file", "Same audio" and two "Near duplicate"s, nothing else
    {
        const auto d = service->duplicatesOf (*db, A);
        CHECK (d.nearChecked);
        const auto* e1 = entryFor (d, copy);
        const auto* e2 = entryFor (d, tagged);
        const auto* e3 = entryFor (d, gain);
        const auto* e4 = entryFor (d, r48);
        REQUIRE (e1);
        REQUIRE (e2);
        REQUIRE (e3);
        REQUIRE (e4);
        CHECK (e1->kind == Classification::identicalFile);
        CHECK (e2->kind == Classification::sameAudio);
        CHECK (e3->kind == Classification::nearDuplicate);
        CHECK (e4->kind == Classification::nearDuplicate);
        CHECK (e3->score.value_or (0) >= sv::similarity::ClassificationThresholds {}.nearMedium);
        CHECK (e4->score.value_or (0) >= sv::similarity::ClassificationThresholds {}.nearMedium);
        CHECK (e4->relation == "resample");
        CHECK (e3->relation == "gain");    // the stored levels differ by 6 dB
        CHECK (d.entries.size() == 4);
        CHECK (std::string (sv::similarity::classificationLabel (e3->kind)) == "Near duplicate");
        std::printf ("near-duplicate scores on generated audio: gain %.4f, 48 kHz %.4f\n", e3->score.value_or (0), e4->score.value_or (0));
    }
    {
        const auto d = service->duplicatesOf (*db, kickId);
        CHECK (d.nearChecked);
        CHECK (d.entries.empty());
    }

    // Find Similar Sounds: the Reese's own audio (its copies) is never a result; its near duplicates come first
    for (const auto mode : { svc::CompareBy::spectral, svc::CompareBy::pitchIndependent })
    {
        INFO (svc::modeInfo (mode).label);
        const auto r = service->findSimilar (*db, A, mode, 5);
        REQUIRE (r.state == svc::SimilarResult::State::ok);
        CHECK (r.searched == nonSilent);
        REQUIRE (r.matches.size() == 5);
        std::set<std::int64_t> top2 { r.matches[0].sampleId, r.matches[1].sampleId };
        CHECK (top2 == std::set<std::int64_t> { gain, r48 });
        CHECK (r.matches[0].duplicate == Classification::nearDuplicate);
        for (std::size_t i = 0; i < r.matches.size(); ++i)
        {
            CHECK (r.matches[i].sampleId != A);
            CHECK (r.matches[i].sampleId != copy);
            CHECK (r.matches[i].sampleId != tagged);
            CHECK (r.matches[i].sampleId != silence);
            if (i > 0) CHECK (r.matches[i].score <= r.matches[i - 1].score);
            if (r.matches[i].sampleId != gain && r.matches[i].sampleId != r48) CHECK_FALSE (r.matches[i].duplicate.has_value());
        }
        CHECK (r.matches[0].score > r.matches[2].score);
    }
    {
        const auto r = service->findSimilar (*db, silence, svc::CompareBy::spectral, 5);
        CHECK (r.state == svc::SimilarResult::State::notIndexable);
        CHECK (r.reason.find ("silent") != std::string::npos);
        CHECK (service->findSimilar (*db, 999999, svc::CompareBy::spectral, 5).state == svc::SimilarResult::State::unknownSample);
    }

    // The near group (star): the 48 kHz file represents it (higher rate), the Reese and the -6 dB copy are members
    {
        const auto groups = nearGroups (*db);
        REQUIRE (groups.size() == 1);
        CHECK (groups[0] == std::set<std::int64_t> { aRep, gain, r48 });
        CHECK (groups[0].count (gain));
        CHECK (groups[0].count (r48));
        CHECK (count (*db, "SELECT count(*) FROM duplicate_groups WHERE kind = 'near' AND method_version = 'near-duplicate/0.1-proto' AND threshold > 0.874"
                           " AND threshold < 0.875 AND representative_id = " + std::to_string (r48)) == 1);
        CHECK (count (*db, "SELECT count(*) FROM duplicate_members WHERE score IS NULL") == 1);   // the representative
    }

    // Your decision wins and is kept: "Not a duplicate" for the -6 dB copy against the representative
    const auto decisionsBefore = count (*db, "SELECT count(*) FROM near_duplicate_decisions");
    {
        const auto d = service->duplicatesOf (*db, r48);
        const auto* e = entryFor (d, gain);
        REQUIRE (e);
        REQUIRE (service->decide (*db, r48, gain, PairDecision::notDuplicate, e->score).ok());
        REQUIRE (service->waitIdle (60s));
        CHECK_FALSE (grouped (*db, r48, gain));
        CHECK (grouped (*db, r48, aRep));
        const auto after = service->duplicatesOf (*db, gain);
        const auto* back = entryFor (after, r48);
        REQUIRE (back);
        CHECK (back->yours == PairDecision::notDuplicate);
        const auto sim = service->findSimilar (*db, r48, svc::CompareBy::spectral, 5);
        for (const auto& m : sim.matches)
            if (m.sampleId == gain) CHECK_FALSE (m.duplicate.has_value());
        CHECK (count (*db, "SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL AND decision = 'not_duplicate'"
                           " AND suggested_by = 'near-duplicate/0.1-proto' AND decoder_lo LIKE 'dr_wav%' AND decoder_hi LIKE 'dr_wav%' AND score IS NOT NULL") == 1);
        CHECK (service->decide (*db, A, copy, PairDecision::notDuplicate, std::nullopt).error().code == "same_audio");
    }

    // A rescan with nothing changed computes nothing again; the decision still applies
    scan (L.dbFile);
    service->requestUpdate (true);
    REQUIRE (service->waitIdle (60s));
    CHECK (service->status().done == computedFirst);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors") == 2 * nonSilent);
    CHECK_FALSE (grouped (*db, r48, gain));

    // Incremental: a new file is computed alone and joins the group
    svtest::writeWav (L.root / "Bass" / "Reese_A -3dB.wav", scaled (reese(), 0.7), rate, 1);
    scan (L.dbFile);
    service->requestUpdate (true);
    REQUIRE (service->waitIdle (120s));
    CHECK (service->status().done == computedFirst + 1);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors") == 2 * (nonSilent + 1));
    const auto gain3 = idOf (*db, "Reese_A -3dB.wav");
    CHECK (grouped (*db, r48, gain3));
    CHECK_FALSE (grouped (*db, r48, gain));

    // History: a new decision replaces the old one (ended, never edited); withdrawing ends it; nothing is deleted
    REQUIRE (service->decide (*db, gain, r48, PairDecision::confirmedDuplicate, std::nullopt).ok());
    REQUIRE (service->waitIdle (60s));
    CHECK (grouped (*db, r48, gain));
    CHECK (count (*db, "SELECT count(*) FROM near_duplicate_decisions WHERE end_reason = 'replaced'") == 1);
    REQUIRE (service->withdraw (*db, gain, r48).ok());
    REQUIRE (service->waitIdle (60s));
    CHECK (count (*db, "SELECT count(*) FROM near_duplicate_decisions WHERE end_reason = 'withdrawn'") == 1);
    CHECK (count (*db, "SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL") == 0);
    CHECK (count (*db, "SELECT count(*) FROM near_duplicate_decisions") == decisionsBefore + 2);
    CHECK (grouped (*db, r48, gain));   // no decision: the verified score decides again

    // A restart loads the indexes from the database and the cache: nothing is computed again
    const auto indexed = service->status().indexed;
    service.reset();
    service = std::make_unique<svc::LibrarySimilarity> (L.options());
    REQUIRE (service->waitIdle (60s));
    CHECK (service->status().indexed == indexed);
    CHECK (service->findSimilar (*db, A, svc::CompareBy::spectral, 3).state == svc::SimilarResult::State::ok);
    service->requestUpdate();
    REQUIRE (service->waitIdle (60s));
    CHECK (service->status().done == 0);

    // The cache is derived data: without it, everything is recomputed and the stored vectors are kept as they are
    service.reset();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator (L.cache.parent_path()))
        fs::remove (e.path(), ec);
    service = std::make_unique<svc::LibrarySimilarity> (L.options());
    service->requestUpdate();
    REQUIRE (service->waitIdle (180s));
    CHECK (service->status().done == distinct + 1);
    CHECK (count (*db, "SELECT count(*) FROM feature_vectors") == 2 * (nonSilent + 1));
    CHECK (grouped (*db, r48, gain3));
    service.reset();

    // Rule 1: no library file was written
    const auto after = hashAll (L.root);
    for (const auto& [path, h] : before)
    {
        INFO (path);
        REQUIRE (after.count (path));
        CHECK (after.at (path) == h);
    }
}

TEST_CASE ("similarity service: queries, decisions and pausing while the indexer runs", "[similarity][integration][service][threads]")
{
    Library L;
    // 6 families x 4 variants (gain, 48 kHz, a little noise) and some hats: enough items for the queries to meet the writes
    for (int f = 0; f < 6; ++f)
    {
        const double base = 41.2 * std::pow (2.0, f / 5.0);
        const auto x = envelope (saws ({ base, base * 1.007, base * 3.01 }, 0.9 + 0.1 * f, 0.25), rate, 0.005, 0.6);
        const auto dir = L.root / ("Family " + std::to_string (f));
        svtest::writeWav (dir / "a.wav", x, rate, 1);
        svtest::writeWav (dir / "b -4dB.wav", scaled (x, 0.63), rate, 1);
        svtest::writeWav (dir / "c 48k.wav", resampled48k (x), 48000, 1);
        auto noisy = x;
        const auto n = svtest::noise (0.003, (double) x.size() / rate, rate, 100 + (unsigned) f);
        for (std::size_t i = 0; i < noisy.size() && i < n.size(); ++i) noisy[i] += n[i];
        svtest::writeWav (dir / "d noise.wav", noisy, rate, 1);
    }
    for (unsigned h = 0; h < 6; ++h)
        svtest::writeWav (L.root / "Hats" / ("hat " + std::to_string (h) + ".wav"), hat (40 + h), rate, 1);
    {
        auto db = sv::db::openLibraryDatabase (L.dbFile);
        sv::library::registerLibrary (*db, L.root, "Samples");
    }
    scan (L.dbFile);
    auto writer = sv::db::openLibraryDatabase (L.dbFile);
    std::vector<std::int64_t> ids;
    {
        auto q = writer->prepare ("SELECT id FROM sample_files ORDER BY id");
        while (q.step()) ids.push_back (q.int64 (0));
    }
    REQUIRE (ids.size() == 30);

    auto opt = L.options();
    opt.batch = 3;
    opt.beforeItemForTests = [] { std::this_thread::sleep_for (2ms); };
    auto service = std::make_unique<svc::LibrarySimilarity> (opt);
    service->requestUpdate();
    std::atomic<bool> done { false };
    std::atomic<int> queries { 0 }, failures { 0 };
    auto reader = [&] (unsigned seed)
    {
        auto conn = sv::db::Database::open (L.dbFile, sv::db::Database::Mode::readOnly);
        std::mt19937 g (seed);
        while (! done.load())
        {
            const auto id = ids[g() % ids.size()];
            try
            {
                const auto r = service->findSimilar (*conn, id, g() % 2 ? svc::CompareBy::spectral : svc::CompareBy::pitchIndependent, 5);
                (void) service->duplicatesOf (*conn, id);
                for (std::size_t i = 1; i < r.matches.size(); ++i)
                    if (r.matches[i].score > r.matches[i - 1].score) ++failures;
                (void) service->status();
                ++queries;
            }
            catch (const std::exception&) { ++failures; }
        }
    };
    std::thread r1 (reader, 1), r2 (reader, 2);
    std::atomic<int> pitchQueries { 0 };
    std::thread r3 ([&]   // the pitch-relations query decodes on its caller's thread and shares a cache of prepared items
    {
        auto conn = sv::db::Database::open (L.dbFile, sv::db::Database::Mode::readOnly);
        for (int i = 0; i < 6 && ! done.load(); ++i)
        {
            try
            {
                const auto p = service->pitchRelationsOf (*conn, ids[(std::size_t) (i * 5) % ids.size()], 6);
                if (p.state == svc::PitchResult::State::ok && p.verified + p.unreadable != p.candidates) ++failures;
                ++pitchQueries;
            }
            catch (const std::exception&) { ++failures; }
        }
    });
    std::thread pauser ([&]
    {
        for (int i = 0; i < 20 && ! done.load(); ++i)
        {
            service->setPaused (true);
            std::this_thread::sleep_for (3ms);
            service->setPaused (false);
            std::this_thread::sleep_for (7ms);
        }
        service->setPaused (false);
    });
    // decisions from "the interface" while indexing runs
    for (int i = 0; i < 10; ++i)
    {
        const auto a = ids[(std::size_t) i % 24], b = ids[((std::size_t) i + 1) % 24];
        const auto r = service->decide (*writer, a, b, i % 2 ? PairDecision::confirmedDuplicate : PairDecision::notDuplicate, std::nullopt);
        if (! r.ok()) CHECK (r.error().code == "same_audio");
        std::this_thread::sleep_for (5ms);
    }
    pauser.join();
    const bool idle = service->waitIdle (300s);   // checked after the joins: a REQUIRE that fails with the readers still running would end the process
    done = true;
    r1.join();
    r2.join();
    r3.join();
    REQUIRE (idle);
    CHECK (failures.load() == 0);
    CHECK (queries.load() > 0);
    const auto st = service->status();
    INFO (st.lastError);
    CHECK (st.lastError.empty());
    CHECK (st.indexed == 30);

    // The same answers from a fresh instance that only loads what was stored
    std::map<std::int64_t, std::vector<std::int64_t>> answers;
    for (const auto id : ids)
        for (const auto& m : service->findSimilar (*writer, id, svc::CompareBy::spectral, 5).matches)
            answers[id].push_back (m.sampleId);
    auto groups = nearGroups (*writer);
    std::sort (groups.begin(), groups.end());
    service.reset();
    auto again = std::make_unique<svc::LibrarySimilarity> (L.options());
    REQUIRE (again->waitIdle (60s));
    for (const auto id : ids)
    {
        std::vector<std::int64_t> v;
        for (const auto& m : again->findSimilar (*writer, id, svc::CompareBy::spectral, 5).matches)
            v.push_back (m.sampleId);
        CHECK (v == answers[id]);
    }
    again->requestUpdate();
    REQUIRE (again->waitIdle (60s));
    CHECK (again->status().done == 0);
    auto regrouped = nearGroups (*writer);
    std::sort (regrouped.begin(), regrouped.end());
    CHECK (regrouped == groups);
    // each family's four files are near duplicates of each other (verified scores), unless a decision split them
    std::printf ("threads: %d queries during indexing, %lld comparisons, %lld near pairs, %zu groups\n", queries.load(),
                 (long long) st.comparisons, (long long) st.nearPairs, groups.size());
}

TEST_CASE ("similarity service: \"Repitched copy\" and \"Same sound, other note\" (D-44, D-45) for one sample", "[similarity][integration][service][pitch]")
{
    Library L;
    const auto r = reese();
    svtest::writeWav (L.root / "Bass" / "Reese.wav", r, rate, 1);
    svtest::writeWav (L.root / "Bass" / "Reese -6dB.wav", scaled (r, 0.5), rate, 1);                 // a near duplicate, not a pitch relation
    {
        // a sampler-style repitch, 2 semitones up: played faster, so higher and shorter (as audio_gen.make_variant)
        const double ratio = std::pow (2.0, 2.0 / 12.0);
        const auto y = sv::similarity::resamplePoly (std::vector<double> (r.begin(), r.end()), 1000, (std::int64_t) std::llround (1000 * ratio));
        svtest::writeWav (L.root / "Bass" / "Reese +2 repitched.wav", std::vector<float> (y.begin(), y.end()), rate, 1);
    }
    {
        // the same patch played 3 semitones higher and rendered separately: the same duration (another note)
        const double k = std::pow (2.0, 3.0 / 12.0);
        svtest::writeWav (L.root / "Bass" / "Reese other note.wav", envelope (saws ({ 55.0 * k, 55.37 * k, 110.2 * k }, 1.6, 0.3), rate, 0.01, 1.2), rate, 1);
    }
    svtest::writeWav (L.root / "Drums" / "Kick.wav", kick(), rate, 1);
    svtest::writeWav (L.root / "Drums" / "Hat.wav", hat (9), rate, 1);
    svtest::writeWav (L.root / "Keys" / "Pad.wav", pad(), rate, 1);
    const auto before = hashAll (L.root);
    {
        auto db = sv::db::openLibraryDatabase (L.dbFile);
        sv::library::registerLibrary (*db, L.root, "Samples");
    }
    scan (L.dbFile);
    auto db = sv::db::openLibraryDatabase (L.dbFile);
    auto service = std::make_unique<svc::LibrarySimilarity> (L.options());
    service->requestUpdate();
    REQUIRE (service->waitIdle (180s));
    const auto reeseId = idOf (*db, "Reese.wav"), gain = idOf (*db, "Reese -6dB.wav"), up = idOf (*db, "Reese +2 repitched.wav"),
               other = idOf (*db, "Reese other note.wav");

    auto find = [] (const svc::PitchResult& p, std::int64_t id) -> const svc::PitchEntry*
    {
        for (const auto& e : p.entries) if (e.sampleId == id) return &e;
        return nullptr;
    };
    const auto p = service->pitchRelationsOf (*db, reeseId, 10);
    REQUIRE (p.state == svc::PitchResult::State::ok);
    CHECK (p.method == "pitch-variant/0.2-proto");
    CHECK (p.resampling == "r8brain.24/7.7, unfused");      // ADR-0045
    CHECK (p.verified == p.candidates);
    CHECK (p.unreadable == 0);
    const auto* rep = find (p, up);
    REQUIRE (rep);
    CHECK (rep->kind == Classification::repitchedCopy);
    CHECK (std::string (sv::similarity::classificationLabel (rep->kind)) == "Repitched copy");
    CHECK (rep->mode == "varispeed");
    CHECK (std::abs (rep->semitones - 2.0) < 0.1);
    const auto* on = find (p, other);
    REQUIRE (on);
    CHECK (on->kind == Classification::sameSoundOtherNote);
    CHECK (std::string (sv::similarity::classificationLabel (on->kind)) == "Same sound, other note");
    CHECK (std::abs (on->semitones - 3.0) < 0.1);
    CHECK_FALSE (on->noteSelf.has_value());          // no root note of yours: no note is shown (D-45)
    CHECK_FALSE (on->noteOther.has_value());
    CHECK (find (p, gain) == nullptr);               // the gain copy stays a near duplicate (no shift explains it)
    for (const auto& e : p.entries)
        CHECK ((e.sampleId == up || e.sampleId == other));
    std::printf ("pitch relations of the generated Reese: repitched %.4f (%+.2f st, %s), other note %.4f (%+.2f st, %s); %d candidates in %.0f ms\n",
                 rep->score, rep->semitones, rep->mode.c_str(), on->score, on->semitones, on->mode.c_str(), p.candidates, p.milliseconds);
    {
        const auto d = service->duplicatesOf (*db, reeseId);
        const auto* g = entryFor (d, gain);
        REQUIRE (g);
        CHECK (g->kind == Classification::nearDuplicate);
    }

    // D-45: your root notes are shown beside "Same sound, other note"; they agree with the measured 3 semitones
    sv::library::setUserAttribute (*db, reeseId, "root_note", 33.0, std::nullopt, false);   // A1
    sv::library::setUserAttribute (*db, other, "root_note", 36.0, std::nullopt, false);     // C2
    {
        const auto q = service->pitchRelationsOf (*db, reeseId, 10);
        const auto* e = find (q, other);
        REQUIRE (e);
        CHECK (e->noteSelf == std::optional<std::string> ("A1"));
        CHECK (e->noteOther == std::optional<std::string> ("C2"));
    }
    CHECK (service->pitchRelationsOf (*db, 999999, 10).state == svc::PitchResult::State::unknownSample);
    service.reset();
    const auto after = hashAll (L.root);
    CHECK (after == before);   // rule 1: nothing written in the library
}

TEST_CASE ("similarity service: the experimental near-duplicate suggestions switch, both states; and nothing in the library or the catalogue changes", "[similarity][integration][service][switch]")
{
    Library L;
    writeLibrary (L);
    const auto filesBefore = hashAll (L.root);
    auto listing = [&]
    {
        std::map<std::string, std::pair<std::uintmax_t, fs::file_time_type>> m;
        for (const auto& e : fs::recursive_directory_iterator (L.root))
            m[e.path().string()] = e.is_regular_file() ? std::make_pair (e.file_size(), e.last_write_time()) : std::make_pair (std::uintmax_t { 0 }, fs::file_time_type {});
        return m;
    };
    const auto listingBefore = listing();
    {
        auto db = sv::db::openLibraryDatabase (L.dbFile);
        sv::library::registerLibrary (*db, L.root, "Samples");
    }
    scan (L.dbFile);
    auto db = sv::db::openLibraryDatabase (L.dbFile);
    // every catalogue table a similarity feature could be tempted to touch, row by row
    auto catalogue = [&]
    {
        std::string all;
        for (const char* table : { "sample_files", "folders", "libraries", "sample_features", "sample_attributes", "sample_labels", "collection_items", "collection_nodes" })
        {
            all += std::string (table) + ":" + std::to_string (db->scalarInt (std::string ("SELECT count(*) FROM ") + table)) + ";";
        }
        auto q = db->prepare ("SELECT id, uuid, library_id, folder_id, rel_path, filename, size_bytes, mtime_ns, hex(content_hash), hex(audio_hash), status, scan_stage,"
                              " COALESCE(duration_ms, -1), COALESCE(sample_rate, -1), COALESCE(last_analysed_at, ''), COALESCE(content_type, '') FROM sample_files ORDER BY id");
        while (q.step())
            for (int c = 0; c < 16; ++c) all += q.text (c) + "\x1f";
        auto a = db->prepare ("SELECT sample_id, attr_key, COALESCE(value_text, ''), COALESCE(value_num, ''), source, locked FROM sample_attributes ORDER BY sample_id, attr_key");
        while (a.step())
            for (int c = 0; c < 6; ++c) all += a.text (c) + "\x1f";
        return sv::xxh3_128 (all.data(), all.size()).hex();
    };
    const auto catalogueBefore = catalogue();

    svc::Options off = L.options();
    off.experimentalNearDuplicates = false;
    auto service = std::make_unique<svc::LibrarySimilarity> (off);
    CHECK_FALSE (service->experimentalNearDuplicates());
    CHECK (svc::Options {}.experimentalNearDuplicates == svc::experimentalNearDuplicatesDefault);   // the one constant
    CHECK_FALSE (svc::experimentalNearDuplicatesDefault);   // owner item 3 = b (D-58): off unless the user turns it on
    service->requestUpdate();
    REQUIRE (service->waitIdle (180s));
    const auto A = idOf (*db, "Reese_A.wav"), copy = idOf (*db, "Reese_A copy.wav"), tagged = idOf (*db, "Reese_A tagged.wav");
    const auto gain = idOf (*db, "Reese_A -6dB.wav"), r48 = idOf (*db, "Reese_A 48k.wav");

    // off: identical file and same audio as ever; no near duplicate anywhere; Find Similar the same list, unlabelled
    const auto dOff = service->duplicatesOf (*db, A);
    CHECK (dOff.nearSwitchedOff);
    REQUIRE (dOff.entries.size() == 2);
    CHECK (entryFor (dOff, copy)->kind == Classification::identicalFile);
    CHECK (entryFor (dOff, tagged)->kind == Classification::sameAudio);
    const auto sOff = service->findSimilar (*db, A, svc::CompareBy::spectral, 5);
    REQUIRE (sOff.state == svc::SimilarResult::State::ok);
    for (const auto& m : sOff.matches) CHECK_FALSE (m.duplicate.has_value());
    const auto pitchOff = service->pitchRelationsOf (*db, A, 6);
    CHECK (pitchOff.state == svc::PitchResult::State::ok);   // the pitch relationships do not depend on the switch

    // on: the same service, the same stored data: the suggestions appear, the rest is identical
    service->setExperimentalNearDuplicates (true);
    const auto dOn = service->duplicatesOf (*db, A);
    CHECK_FALSE (dOn.nearSwitchedOff);
    REQUIRE (dOn.entries.size() == 4);
    CHECK (entryFor (dOn, copy)->kind == Classification::identicalFile);
    CHECK (entryFor (dOn, tagged)->kind == Classification::sameAudio);
    CHECK (entryFor (dOn, gain)->kind == Classification::nearDuplicate);
    CHECK (entryFor (dOn, r48)->kind == Classification::nearDuplicate);
    const auto sOn = service->findSimilar (*db, A, svc::CompareBy::spectral, 5);
    REQUIRE (sOn.matches.size() == sOff.matches.size());
    bool labelled = false;
    for (std::size_t i = 0; i < sOn.matches.size(); ++i)
    {
        CHECK (sOn.matches[i].sampleId == sOff.matches[i].sampleId);
        CHECK (sOn.matches[i].score == sOff.matches[i].score);
        labelled = labelled || sOn.matches[i].duplicate.has_value();
    }
    CHECK (labelled);
    const auto pitchOn = service->pitchRelationsOf (*db, A, 6);
    CHECK (pitchOn.entries.size() == pitchOff.entries.size());

    // a decision made while on is kept while off, and shown again when on
    REQUIRE (service->decide (*db, A, gain, PairDecision::notDuplicate, 1.0).ok());
    REQUIRE (service->waitIdle (60s));
    service->setExperimentalNearDuplicates (false);
    CHECK (service->duplicatesOf (*db, A).entries.size() == 2);
    CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL") == 1);
    service->setExperimentalNearDuplicates (true);
    REQUIRE (entryFor (service->duplicatesOf (*db, A), gain) != nullptr);
    CHECK (entryFor (service->duplicatesOf (*db, A), gain)->yours == PairDecision::notDuplicate);
    REQUIRE (service->withdraw (*db, A, gain).ok());
    REQUIRE (service->waitIdle (60s));
    service.reset();

    // Suggestions only (D-52): after indexing, both switch states, every query, a decision, its withdrawal and two
    // regroupings, no library file or folder was added, removed, renamed, resized, re-dated or changed, and no
    // catalogue row of the samples, folders, libraries, measurements, attributes, labels or collections differs.
    CHECK (hashAll (L.root) == filesBefore);
    CHECK (listing() == listingBefore);
    CHECK (catalogue() == catalogueBefore);
}
