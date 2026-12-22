// D-46 ("Keep my earlier decisions"): the preview over real scanner output on the schema-14 chain (Stream E, with
// Stream A's audio-hash successions, migration 0014). Your pair decisions are recorded through the service, the
// files are decoded again by the real scanner with a stand-in hash method (frames bit-identical) or a stand-in
// decoder change (frames differ), and keep::preview is run on what the database holds. Read-only: nothing is
// recorded, no run is started (the action waits for the owner, Q55 and Q57). Generated audio only.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity_service/KeepDecisionsDb.h"
#include "sv/similarity_service/LibrarySimilarity.h"

#include <cmath>
#include <cstdio>
#include <functional>

namespace fs = std::filesystem;
namespace svc = sv::similarity::service;
namespace keep = sv::similarity::keep;
using sv::similarity::PairDecision;

namespace {

constexpr int rate = 44100;

std::vector<float> tone (double hz, double seconds, double gain)
{
    auto x = svtest::saw (hz, 0.4 * gain, seconds, rate);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (x[i] * std::exp (-(double) i / rate / 0.6));
    return x;
}

struct Lib
{
    svtest::TempDir t;
    fs::path root = t.path / "Samples", dbFile = t.path / "library.sqlite";
    Lib()
    {
        svtest::writeWav (root / "Bass.wav", tone (55.0, 1.2, 1.0), rate, 1);
        svtest::writeWav (root / "Bass -6dB.wav", tone (55.0, 1.2, 0.5), rate, 1);
        svtest::writeWav (root / "Lead.wav", tone (440.0, 0.8, 1.0), rate, 1);
        svtest::writeWav (root / "Hat.wav", svtest::noise (0.5, 0.15, rate, 3), rate, 1);
        auto db = sv::db::openLibraryDatabase (dbFile);
        REQUIRE (sv::db::schemaVersion (*db) >= 14);
        REQUIRE (sv::library::recordsAudioHashSuccessions (*db));
        sv::library::registerLibrary (*db, root, "Samples");
    }
    void scan (const std::string& method = {}, std::function<void (float*, std::int64_t, int)> frames = {})
    {
        sv::library::ScanOptions o;
        o.threads = 2;
        o.full = true;
        o.reason = "keep-decisions preview test";
        o.pcmHashMethodForTests = method;
        o.decodedFramesForTests = std::move (frames);
        sv::library::Scanner s (dbFile, o);
        s.start();
        s.wait();
        REQUIRE (s.lastError().empty());
    }
    std::int64_t id (sv::db::Database& db, const char* name)
    {
        auto q = db.prepare ("SELECT id FROM sample_files WHERE filename = ?");
        q.bind (1, name);
        REQUIRE (q.step());
        return q.int64 (0);
    }
    /** Your two decisions, through the service: "Not a duplicate" and "Is a duplicate". */
    void decide (sv::db::Database& db)
    {
        svc::Options o;
        o.database = dbFile;
        o.cache = t.path / "cache" / "similarity-cache.sqlite";
        svc::LibrarySimilarity service (o);
        REQUIRE (service.decide (db, id (db, "Bass.wav"), id (db, "Bass -6dB.wav"), PairDecision::notDuplicate, 0.99).ok());
        REQUIRE (service.decide (db, id (db, "Lead.wav"), id (db, "Hat.wav"), PairDecision::confirmedDuplicate, std::nullopt).ok());
    }
};

sv::Hash128 audioOf (sv::db::Database& db, std::int64_t id)
{
    auto q = db.prepare ("SELECT audio_hash FROM sample_files WHERE id = ?");
    q.bind (1, id);
    REQUIRE (q.step());
    sv::Hash128 h;
    const auto b = q.blob (0);
    REQUIRE (b.size() == 16);
    std::copy (b.begin(), b.end(), h.bytes.begin());
    return h;
}

} // namespace

TEST_CASE ("keep decisions (D-46): a hash-method change keeps both decisions, previewed from the scanner's successions", "[similarity][service][keep][integration]")
{
    Lib L;
    L.scan();
    auto db = sv::db::openLibraryDatabase (L.dbFile);
    L.decide (*db);
    CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decision_state") == 2);
    const auto bass = L.id (*db, "Bass.wav"), quiet = L.id (*db, "Bass -6dB.wav"), lead = L.id (*db, "Lead.wav"), hat = L.id (*db, "Hat.wav");

    // decoded again with a stand-in for a new PCM-hash method: bit-identical frames, new audio hashes
    L.scan ("sv-pcm-f32le/test-2");
    CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decision_state") == 0);   // the decisions match nothing now

    const auto in = svc::readKeepInputs (*db);
    CHECK (in.recordsSuccessions);
    CHECK (in.active.size() == 2);
    REQUIRE (in.successions.size() == 4);
    CHECK (in.samples.size() == 4);
    // the mapping of the scanner's rows
    const auto raw = sv::library::audioHashSuccessions (*db, 0);
    REQUIRE (raw.size() == in.successions.size());
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        const auto& r = raw[i];
        const auto& k = in.successions[i];
        CHECK (k.id == r.id);
        CHECK (k.sampleId == r.sampleId);
        CHECK (std::equal (r.contentHash.begin(), r.contentHash.end(), k.contentHash.bytes.begin()));
        CHECK (std::equal (r.oldAudioHash.begin(), r.oldAudioHash.end(), k.oldAudio.bytes.begin()));
        CHECK (std::equal (r.newAudioHash.begin(), r.newAudioHash.end(), k.newAudio.bytes.begin()));
        CHECK (k.oldHashMethod == "sv-pcm-f32le/1");
        CHECK (k.newHashMethod == "sv-pcm-f32le/test-2");
        CHECK (k.oldDecoder == r.oldDecoder);
        CHECK (k.newDecoder == r.newDecoder);
        CHECK (k.evidence == keep::Evidence::framesIdentical);
        CHECK (k.newAudio == audioOf (*db, k.sampleId));
    }

    const auto runsBefore = db->scalarInt ("SELECT count(*) FROM decision_keep_runs");
    const auto decisionsBefore = db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions");
    const auto p = svc::previewKeepDecisions (*db);
    REQUIRE (p.items.size() == 2);
    CHECK (p.kept() == 2);
    CHECK (p.toReview() == 0);
    for (const auto& item : p.items)
    {
        CHECK (item.outcome == keep::Outcome::keep);
        CHECK (item.reason == keep::Reason::framesIdentical);
        CHECK (item.successions.size() == 2);
        REQUIRE (item.newLo);
        REQUIRE (item.newHi);
        const auto pairOf = [&] (std::int64_t a, std::int64_t b)
        {
            auto x = audioOf (*db, a), y = audioOf (*db, b);
            if (y.bytes < x.bytes) std::swap (x, y);
            return std::make_pair (x, y);
        };
        const auto now = std::make_pair (*item.newLo, *item.newHi);
        CHECK ((now == pairOf (bass, quiet) || now == pairOf (lead, hat)));
    }
    // read-only: no run started, no decision recorded or ended
    CHECK (db->scalarInt ("SELECT count(*) FROM decision_keep_runs") == runsBefore);
    CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions") == decisionsBefore);
    CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL") == 2);
}

TEST_CASE ("keep decisions (D-46): a decoder whose frames changed sends every decision to review", "[similarity][service][keep][integration]")
{
    Lib L;
    L.scan();
    auto db = sv::db::openLibraryDatabase (L.dbFile);
    L.decide (*db);
    // a stand-in for a decoder whose output changed (the same hash method): frames_differ
    L.scan ({}, [] (float* x, std::int64_t n, int ch) { for (std::int64_t i = 0; i < n * ch; ++i) x[i] *= 0.5f; });
    const auto in = svc::readKeepInputs (*db);
    REQUIRE (in.successions.size() == 4);
    for (const auto& s : in.successions)
        CHECK (s.evidence == keep::Evidence::framesDiffer);
    const auto p = svc::previewKeepDecisions (*db);
    REQUIRE (p.items.size() == 2);
    CHECK (p.kept() == 0);
    CHECK (p.toReview() == 2);
    for (const auto& item : p.items)
    {
        CHECK (item.outcome == keep::Outcome::review);
        CHECK (item.reason == keep::Reason::earlierDecoding);
        CHECK_FALSE (item.newLo.has_value());
    }
    CHECK (db->scalarInt ("SELECT count(*) FROM decision_keep_runs") == 0);
}
