// Inter-stream integration test, row "Similarity" of docs/parallel/INTEGRATION-TESTS.md (D-48), Stream E with
// Stream D, on the integration branch (develop + all six streams + migrations 0009 to 0012):
// 1. D's C2 embedding/1.2 provider embeds synthetic audio identified by C1's canonical PCM hash (C's
//    sv::render::pcmHash); E's EmbeddingCatalog decides one item per input (sameInput); the vectors are stored
//    in migration 0011's `embeddings` table on a library database that sv_db created and migrated to schema 12,
//    read back, and must keep their C2 identity (inputHash, decoder, region) and their values bit for bit.
// 2. Pair decisions recorded on that database survive a decoder change only under D-46's rule ("Keep my
//    earlier decisions", E's keep-decisions/0.1-proto): kept only with frames_identical evidence and your
//    confirmation, recorded with carried_from and an audit trail, undoable; everything else goes to review
//    and records nothing.
// The provider is D's only C2 implementation today, sv::ml::testing::BandEnergyProvider (deterministic, for
// tests; no production model is chosen yet, D-13). Synthetic audio only; nothing outside a temporary folder.
#include <catch2/catch_test_macros.hpp>
#include "sv/db/Database.h"
#include "sv/ml/testing/BandEnergyProvider.h"
#include "sv/render/Render.h"
#include "sv/similarity/EmbeddingCatalog.h"
#include "sv/similarity/KeepDecisions.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <cstring>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

/** A temporary folder of its own (random name), removed with everything in it; declared first in a test. */
struct TempDir
{
    std::filesystem::path path;
    TempDir()
    {
        std::random_device rd;
        std::mt19937_64 g (((std::uint64_t) rd() << 32) ^ (std::uint64_t) rd() ^ (std::uint64_t) std::chrono::steady_clock::now().time_since_epoch().count());
        for (int attempt = 0; attempt < 100; ++attempt)
        {
            char name[48];
            std::snprintf (name, sizeof name, "sv-similarity-int-%016llx", (unsigned long long) g());
            std::error_code ec;
            if (std::filesystem::create_directory (std::filesystem::temp_directory_path() / name, ec) && ! ec)
            {
                path = std::filesystem::temp_directory_path() / name;
                return;
            }
        }
        throw std::runtime_error ("cannot create a unique temporary directory");
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all (path, ec);
    }
    TempDir (const TempDir&) = delete;
    TempDir& operator= (const TempDir&) = delete;
};

namespace c2 = sv::similarity::c2;
namespace keep = sv::similarity::keep;
using sv::similarity::EmbeddingCatalog;
using sv::similarity::ItemId;

constexpr int sampleRate = 44100;

/** Deterministic synthetic sources: 0 a decaying 220 Hz tone with a fifth, 1 a noise burst, 2 a 55 Hz bass. */
sv::render::SourcePcm synth (int kind, std::int64_t frames)
{
    sv::render::SourcePcm p;
    p.sampleRate = sampleRate;
    p.channels.assign (1, std::vector<float> ((std::size_t) frames));
    std::uint64_t s = 0x9E3779B97F4A7C15ull * (std::uint64_t) (kind + 1);
    for (std::int64_t i = 0; i < frames; ++i)
    {
        const double t = (double) i / sampleRate;
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        const double noise = (double) (s >> 11) * 0x1p-53 * 2.0 - 1.0;
        double v = 0;
        if (kind == 0) v = (0.5 * std::sin (2 * 3.141592653589793 * 220 * t) + 0.25 * std::sin (2 * 3.141592653589793 * 330 * t)) * std::exp (-2.0 * t);
        if (kind == 1) v = 0.6 * noise * std::exp (-6.0 * t);
        if (kind == 2) v = 0.7 * std::sin (2 * 3.141592653589793 * 55 * t) * std::exp (-1.0 * t);
        p.channels[0][(std::size_t) i] = (float) v;
    }
    return p;
}

c2::PcmInfo infoOf (const sv::render::SourcePcm& p, const std::string& decoder)
{
    c2::PcmInfo info;
    info.channels = (int) p.channels.size();
    info.sampleRate = p.sampleRate;
    info.frames = p.frames();
    info.pcmHash = sv::render::pcmHash (p);
    info.decoder = decoder;
    return info;
}

sv::Hash128 hashOf (const std::string& hashText)
{
    sv::Hash128 h;
    const auto hex = c2::hashHexOf (hashText);
    REQUIRE (hex.size() == 32);
    for (std::size_t i = 0; i < 16; ++i)
        h.bytes[i] = (std::uint8_t) std::stoi (std::string (hex.substr (2 * i, 2)), nullptr, 16);
    return h;
}

/** A stand-in for a later PCM hash method (test only): the same frames under another header. */
sv::Hash128 nextMethodHash (const sv::render::SourcePcm& p)
{
    std::string bytes = "sv-pcm-f32le/next-test:" + std::to_string (p.sampleRate) + ":" + std::to_string (p.channels.size());
    for (std::int64_t i = 0; i < p.frames(); ++i)
        for (const auto& ch : p.channels)
            bytes.append (reinterpret_cast<const char*> (&ch[(std::size_t) i]), sizeof (float));
    return sv::xxh3_128 (bytes.data(), bytes.size());
}

std::int64_t insertModel (sv::db::Database& db, const c2::ModelId& m, const std::string& preprocessing, const char* state)
{
    auto st = db.prepare ("INSERT INTO ml_models (name, version, role, sha256, licence, dims, installed_at, state, declared_preprocessing)"
                          " VALUES (?, ?, 'embedding', ?, 'LicenseRef-test-only', 32, '2026-12-14T00:00:00Z', ?, ?)");
    st.bind (1, m.name).bind (2, m.version).bind (3, m.weightsSha256).bind (4, state).bind (5, preprocessing).exec();
    return db.lastInsertId();
}

void storeEmbedding (sv::db::Database& db, ItemId id, std::int64_t modelRow, const c2::Embedding& e)
{
    const auto h = hashOf (std::string (c2::inputHashSource (e.inputHash)));
    auto st = db.prepare ("INSERT INTO embeddings (id, audio_hash, model_id, preprocessing_version, region_start, region_frames, decoder, dtype, vector, created_at)"
                          " VALUES (?, ?, ?, ?, ?, ?, ?, 'f32', ?, '2026-12-14T00:00:00Z')");
    st.bind (1, (std::int64_t) id).bindBlob (2, h.bytes.data(), h.bytes.size()).bind (3, modelRow).bind (4, c2::preprocessingOf (e.inputHash))
      .bind (5, e.region ? e.region->start : (std::int64_t) -1).bind (6, e.region ? e.region->frames : (std::int64_t) 0).bind (7, e.decoder)
      .bindBlob (8, e.values.data(), e.values.size() * sizeof (float)).exec();
}

/** An embedding as read back from the database: inputHash rebuilt as the embedding_samples view does. */
c2::Embedding loadEmbedding (sv::db::Database& db, ItemId id)
{
    auto st = db.prepare ("SELECT m.name, m.version, m.sha256, 'xxh3-128:' || lower(hex(e.audio_hash)) || '/' || e.preprocessing_version,"
                          " e.decoder, e.region_start, e.region_frames, e.vector FROM embeddings e JOIN ml_models m ON m.id = e.model_id WHERE e.id = ?");
    st.bind (1, (std::int64_t) id);
    REQUIRE (st.step());
    c2::Embedding e;
    e.model = { st.text (0), st.text (1), st.text (2) };
    e.inputHash = st.text (3);
    e.decoder = st.text (4);
    if (st.int64 (5) >= 0)
        e.region = c2::EmbeddingRegion { st.int64 (5), st.int64 (6) };
    const auto b = st.blob (7);
    e.values.resize (b.size() / sizeof (float));
    std::memcpy (e.values.data(), b.data(), b.size());
    return e;
}

bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}

} // namespace

TEST_CASE ("similarity integration: D's C2 1.2 embeddings keep their identity through E's catalogue and migration 0011", "[integration][similarity]")
{
    TempDir tmp;
    auto db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
    // lead, migration 13: a fresh library is at the newest built-in schema, which includes 0010 and 0011
    REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    REQUIRE (sv::db::schemaVersion (*db) >= 11);

    sv::ml::testing::BandEnergyProvider provider;
    const auto model = provider.model();
    const auto modelRow = insertModel (*db, model, provider.preprocessingVersion(), "verified");

    const std::int64_t frames = sampleRate;                                  // 1 s each
    const auto tone = synth (0, frames), noise = synth (1, frames);
    const auto toneInfo = infoOf (tone, "dr_wav/0.14.7");
    const auto noiseInfo = infoOf (noise, "dr_flac/0.12.42");
    auto toneOtherDecoder = toneInfo;                                        // the same PCM from another decoder
    toneOtherDecoder.decoder = "dr_mp3/0.6.40";
    const float* toneCh[1] = { tone.channels[0].data() };
    const float* noiseCh[1] = { noise.channels[0].data() };
    const std::int64_t regionStart = 4410, regionFrames = 22050;
    const float* toneRegion[1] = { tone.channels[0].data() + regionStart };

    const auto eTone = provider.embed (toneInfo, toneCh, frames).value();
    const auto eNoise = provider.embed (noiseInfo, noiseCh, frames).value();
    const auto eToneAgain = provider.embed (toneOtherDecoder, toneCh, frames).value();
    const auto eToneRegion = provider.embedRegion (toneInfo, toneRegion, regionStart, regionFrames).value();
    CHECK (eTone.decoder == "dr_wav/0.14.7");                               // C2 1.2: provenance from C1
    CHECK_FALSE (eTone.region.has_value());
    CHECK (eToneRegion.region == c2::EmbeddingRegion { regionStart, regionFrames });
    CHECK (c2::sameInput (eTone, eToneAgain));                               // the decoder is recorded, not compared
    CHECK_FALSE (c2::sameInput (eTone, eToneRegion));                        // a region is another input
    CHECK (sameBits (eTone.values, eToneAgain.values));

    // E's catalogue: one item per input.
    EmbeddingCatalog catalogue (model, provider.preprocessingVersion());
    const auto aTone = catalogue.admit (eTone).value();
    const auto aNoise = catalogue.admit (eNoise).value();
    const auto aRegion = catalogue.admit (eToneRegion).value();
    const auto aAgain = catalogue.admit (eToneAgain).value();
    CHECK ((aTone.added && aNoise.added && aRegion.added));
    CHECK_FALSE (aAgain.added);
    CHECK (aAgain.id == aTone.id);
    CHECK (aAgain.decoderDiffers);
    CHECK (catalogue.size() == 3);

    // Stored per distinct input in migration 0011's table (the catalogue's id is the row id), read back.
    const std::map<ItemId, const c2::Embedding*> stored { { aTone.id, &eTone }, { aNoise.id, &eNoise }, { aRegion.id, &eToneRegion } };
    for (const auto& [id, e] : stored)
        storeEmbedding (*db, id, modelRow, *e);
    CHECK (db->scalarInt ("SELECT count(*) FROM embeddings") == 3);
    CHECK_THROWS_AS (storeEmbedding (*db, 99, modelRow, eToneAgain), sv::db::Error);   // the same input again: UNIQUE
    EmbeddingCatalog reread (model, provider.preprocessingVersion());
    for (const auto& [id, original] : stored)
    {
        const auto back = loadEmbedding (*db, id);
        INFO ("item " << id);
        CHECK (back.inputHash == original->inputHash);
        CHECK (c2::sameInput (back, *original));
        CHECK (c2::comparable (back, *original));
        CHECK (back.decoder == original->decoder);
        CHECK (back.region == original->region);
        CHECK (sameBits (back.values, original->values));
        CHECK (catalogue.find (back) == id);
        const auto r = reread.admit (back).value();                        // a catalogue rebuilt from storage
        CHECK (r.id == id);
        CHECK (reread.entry (r.id)->decoder == original->decoder);
    }
    CHECK (catalogue.itemsOfPcm (toneInfo.pcmHash) == std::vector<ItemId> { aTone.id, aRegion.id });

    // Only a verified model's vectors are stored (migration 0011 with 0010's ml_models.state).
    auto other = model;
    other.version = "2.0-test";
    const auto unverified = insertModel (*db, other, provider.preprocessingVersion(), "installed");
    CHECK_THROWS_AS (storeEmbedding (*db, 98, unverified, eNoise), sv::db::Error);
    // The contract in full (Stream E, 22 December; embedding integration stays blocked on D-13): a model that is not
    // registered at all, and a registered model in every state other than 'verified', is refused; a stored row cannot
    // be moved to such a model; and nothing was stored by the refusals.
    const auto rowsStored = db->scalarInt ("SELECT count(*) FROM embeddings");
    const std::int64_t unregistered = db->scalarInt ("SELECT max(id) FROM ml_models") + 1000;   // no such row
    CHECK_THROWS_AS (storeEmbedding (*db, 97, unregistered, eNoise), sv::db::Error);
    int n = 0;
    for (const char* state : { "failed_checksum", "refused_licence", "removed" })
    {
        auto m = model;
        m.version = std::string ("3.") + std::to_string (n++) + "-test";
        const auto row = insertModel (*db, m, provider.preprocessingVersion(), state);
        INFO (state);
        CHECK_THROWS_AS (storeEmbedding (*db, 90 + n, row, eNoise), sv::db::Error);
        CHECK_THROWS_AS (db->exec ("UPDATE embeddings SET model_id = " + std::to_string (row)), sv::db::Error);
    }
    CHECK_THROWS_AS (db->exec ("UPDATE embeddings SET model_id = " + std::to_string (unregistered)), sv::db::Error);
    CHECK_THROWS_AS (db->exec ("UPDATE embeddings SET model_id = " + std::to_string (unverified)), sv::db::Error);
    CHECK (db->scalarInt ("SELECT count(*) FROM embeddings") == rowsStored);
    CHECK (db->scalarInt ("SELECT count(*) FROM embeddings WHERE model_id <> " + std::to_string (modelRow)) == 0);
    const auto integrity = db->checkIntegrity (false);
    CHECK (integrity.ok);
}

namespace {

struct Pair
{
    std::int64_t id;
    sv::Hash128 lo, hi;
};

Pair recordDecision (sv::db::Database& db, sv::Hash128 a, sv::Hash128 b, const std::string& decoderA, const std::string& decoderB,
                     std::optional<std::int64_t> carriedFrom = std::nullopt)
{
    const bool swap = ! (a.bytes < b.bytes);
    const auto lo = swap ? b : a, hi = swap ? a : b;
    auto st = db.prepare ("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, carried_from,"
                          " decoder_lo, decoder_hi) VALUES (?, ?, 'not_duplicate', 'near-duplicate/0.1-proto', 0.91, '2026-12-01T10:00:00Z', ?, ?, ?)");
    st.bindBlob (1, lo.bytes.data(), 16).bindBlob (2, hi.bytes.data(), 16).bindOpt (3, carriedFrom).bind (4, swap ? decoderB : decoderA)
      .bind (5, swap ? decoderA : decoderB).exec();
    return { db.lastInsertId(), lo, hi };
}

std::vector<keep::Decision> activeDecisions (sv::db::Database& db)
{
    std::vector<keep::Decision> out;
    auto st = db.prepare ("SELECT id, audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, carried_from"
                          " FROM near_duplicate_decisions WHERE ended_at IS NULL ORDER BY id");
    while (st.step())
    {
        keep::Decision d;
        d.id = st.int64 (0);
        const auto lo = st.blob (1), hi = st.blob (2);
        std::memcpy (d.lo.bytes.data(), lo.data(), 16);
        std::memcpy (d.hi.bytes.data(), hi.data(), 16);
        d.decision = st.text (3);
        d.suggestedBy = st.text (4);
        d.score = st.optReal (5);
        d.decidedAt = st.text (6);
        d.carriedFrom = st.optInt (7);
        out.push_back (d);
    }
    return out;
}

/** Records a preview as a run with its items (the audit trail of migration 0011 section 6). */
std::int64_t recordRun (sv::db::Database& db, const keep::Preview& p, const std::vector<keep::Succession>& succ)
{
    auto run = db.prepare ("INSERT INTO decision_keep_runs (rule_version, input_digest, previewed_at, kept, to_review) VALUES (?, ?, '2026-12-14T09:00:00Z', ?, ?)");
    run.bind (1, p.rule).bindBlob (2, p.inputDigest.bytes.data(), 16).bind (3, (std::int64_t) p.kept()).bind (4, (std::int64_t) p.toReview()).exec();
    const auto runId = db.lastInsertId();
    for (const auto& i : p.items)
    {
        std::string evidence = "{\"successions\":[";
        for (std::size_t k = 0; k < i.successions.size(); ++k)
        {
            const auto& s = succ[(std::size_t) i.successions[k] - 1];
            evidence += (k ? "," : "") + std::string ("{\"id\":") + std::to_string (s.id) + ",\"old_decoder\":\"" + s.oldDecoder + "\",\"new_decoder\":\"" + s.newDecoder
                      + "\",\"old_method\":\"" + s.oldHashMethod + "\",\"new_method\":\"" + s.newHashMethod + "\"}";
        }
        evidence += "]}";
        auto item = db.prepare ("INSERT INTO decision_keep_items (run_id, decision_id, outcome, reason, new_hash_lo, new_hash_hi, evidence) VALUES (?, ?, ?, ?, ?, ?, ?)");
        item.bind (1, runId).bind (2, i.decisionId).bind (3, keep::outcomeId (i.outcome)).bind (4, keep::reasonId (i.reason));
        if (i.newLo)
            item.bindBlob (5, i.newLo->bytes.data(), 16).bindBlob (6, i.newHi->bytes.data(), 16);
        else
            item.bindNull (5).bindNull (6);
        item.bind (7, evidence).exec();
    }
    return runId;
}

keep::Succession succession (std::int64_t id, std::int64_t sample, sv::Hash128 content, sv::Hash128 oldAudio, sv::Hash128 newAudio,
                             const std::string& newMethod, const std::string& newDecoder, keep::Evidence e)
{
    return { id, sample, content, oldAudio, newAudio, "sv-pcm-f32le/1", newMethod, "dr_wav/0.14.7", newDecoder, e };
}

} // namespace

TEST_CASE ("similarity integration: pair decisions survive a decoder change only under D-46's rule", "[integration][similarity]")
{
    TempDir tmp;
    auto db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
    // lead, migration 13: a fresh library is at the newest built-in schema, which includes 0010 and 0011
    REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    REQUIRE (sv::db::schemaVersion (*db) >= 11);

    const std::int64_t frames = sampleRate / 2;
    const auto tone = synth (0, frames), bass = synth (2, frames);
    const auto hTone = hashOf (sv::render::pcmHash (tone)), hBass = hashOf (sv::render::pcmHash (bass));
    const auto contentTone = sv::xxh3_128 ("tone.wav bytes", 14), contentBass = sv::xxh3_128 ("bass.wav bytes", 14);
    const auto decided = recordDecision (*db, hTone, hBass, "dr_wav/0.14.7", "dr_wav/0.14.7");
    REQUIRE (activeDecisions (*db).size() == 1);

    SECTION ("frames bit-identical (a new hash method): kept, only on confirmation, recorded, undoable")
    {
        // The update decodes the same frames; only the hash method changed. Evidence: the old method over the
        // new decode gives the old audio hash, for both sides.
        const auto newTone = nextMethodHash (tone), newBass = nextMethodHash (bass);
        const auto evTone = hashOf (sv::render::pcmHash (tone)) == hTone ? keep::Evidence::framesIdentical : keep::Evidence::framesDiffer;
        const auto evBass = hashOf (sv::render::pcmHash (bass)) == hBass ? keep::Evidence::framesIdentical : keep::Evidence::framesDiffer;
        REQUIRE (evTone == keep::Evidence::framesIdentical);
        const std::vector<keep::Succession> succ { succession (1, 1, contentTone, hTone, newTone, "sv-pcm-f32le/next-test", "dr_wav/0.15.0", evTone),
                                                   succession (2, 2, contentBass, hBass, newBass, "sv-pcm-f32le/next-test", "dr_wav/0.15.0", evBass) };
        const std::vector<keep::SampleNow> now { { 1, contentTone, newTone }, { 2, contentBass, newBass } };
        const auto active = activeDecisions (*db);
        const auto p = keep::preview (active, succ, now);
        REQUIRE (p.items.size() == 1);
        CHECK (p.items[0].outcome == keep::Outcome::keep);
        const auto runId = recordRun (*db, p, succ);
        // Without your confirmation nothing is kept.
        CHECK (keep::apply (p, false, active, succ, now).error().code == "not_confirmed");
        CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions") == 1);
        // Confirmed: the same decision on the new pair, carried from the old one; the old one is not ended.
        const auto rows = keep::apply (p, true, active, succ, now).value();
        REQUIRE (rows.size() == 1);
        const auto kept = recordDecision (*db, rows[0].lo, rows[0].hi, "dr_wav/0.15.0", "dr_wav/0.15.0", rows[0].carriedFrom);
        db->exec ("UPDATE decision_keep_items SET new_decision_id = " + std::to_string (kept.id) + " WHERE run_id = " + std::to_string (runId));
        db->exec ("UPDATE decision_keep_runs SET state = 'applied', confirmed_at = '2026-12-14T09:01:00Z' WHERE id = " + std::to_string (runId));
        CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL") == 2);
        CHECK (db->scalarInt ("SELECT carried_from FROM near_duplicate_decisions WHERE id = " + std::to_string (kept.id)) == decided.id);
        // Idempotent: previewing again lists nothing.
        CHECK (keep::preview (activeDecisions (*db), succ, now).items.empty());
        // The audit trail is never deleted, and a run moves only forward.
        CHECK_THROWS_AS (db->exec ("DELETE FROM decision_keep_runs"), sv::db::Error);
        CHECK_THROWS_AS (db->exec ("DELETE FROM decision_keep_items"), sv::db::Error);
        CHECK_THROWS_AS (db->exec ("DELETE FROM near_duplicate_decisions"), sv::db::Error);
        // Undo ends exactly the recorded row.
        std::vector<std::int64_t> activeIds;
        for (const auto& d : activeDecisions (*db))
            activeIds.push_back (d.id);
        const auto u = keep::undo ({ kept.id }, activeIds);
        REQUIRE (u.end == std::vector<std::int64_t> { kept.id });
        db->exec ("UPDATE near_duplicate_decisions SET ended_at = '2026-12-14T09:02:00Z', end_reason = 'undone' WHERE id = " + std::to_string (kept.id));
        db->exec ("UPDATE decision_keep_runs SET state = 'undone', undone_at = '2026-12-14T09:02:00Z' WHERE id = " + std::to_string (runId));
        CHECK_THROWS_AS (db->exec ("UPDATE decision_keep_runs SET state = 'applied', undone_at = NULL WHERE id = " + std::to_string (runId)), sv::db::Error);
        CHECK (activeDecisions (*db).size() == 1);
        CHECK (activeDecisions (*db)[0].id == decided.id);
    }

    SECTION ("the decoder's output changed: listed for review, nothing recorded")
    {
        auto newTone = tone;
        newTone.channels[0][100] = std::nextafter (newTone.channels[0][100], 1.0f);     // one sample, one ulp
        const auto hNew = hashOf (sv::render::pcmHash (newTone));
        REQUIRE_FALSE (hNew == hTone);
        const auto ev = hashOf (sv::render::pcmHash (newTone)) == hTone ? keep::Evidence::framesIdentical : keep::Evidence::framesDiffer;
        CHECK (ev == keep::Evidence::framesDiffer);
        const std::vector<keep::Succession> succ { succession (1, 1, contentTone, hTone, hNew, "sv-pcm-f32le/1", "dr_wav/0.15.0", ev) };
        const std::vector<keep::SampleNow> now { { 1, contentTone, hNew }, { 2, contentBass, hBass } };
        const auto active = activeDecisions (*db);
        const auto p = keep::preview (active, succ, now);
        REQUIRE (p.items.size() == 1);
        CHECK (p.items[0].outcome == keep::Outcome::review);
        CHECK (std::string (keep::reasonId (p.items[0].reason)) == "earlier_decoding");
        recordRun (*db, p, succ);
        CHECK (keep::apply (p, true, active, succ, now).value().empty());
        CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions") == 1);
        CHECK (db->scalarInt ("SELECT count(*) FROM decision_keep_items WHERE outcome = 'review' AND new_hash_lo IS NULL") == 1);
        // The database itself refuses a "keep" without frames_identical evidence.
        CHECK_THROWS_AS (db->exec ("UPDATE decision_keep_items SET outcome = 'keep'"), sv::db::Error);
    }

    SECTION ("the file's bytes changed since the decode, or the library changed since the preview: not kept")
    {
        const auto newTone = nextMethodHash (tone);
        const std::vector<keep::Succession> succ { succession (1, 1, contentTone, hTone, newTone, "sv-pcm-f32le/next-test", "dr_wav/0.15.0",
                                                               keep::Evidence::framesIdentical) };
        const auto edited = sv::xxh3_128 ("tone.wav edited", 15);
        const auto active = activeDecisions (*db);
        auto p = keep::preview (active, succ, { { 1, edited, newTone }, { 2, contentBass, hBass } });
        REQUIRE (p.items.size() == 1);
        CHECK (std::string (keep::reasonId (p.items[0].reason)) == "identity_unverified");
        // A correct preview applied after the library changed is refused as stale.
        const std::vector<keep::SampleNow> now { { 1, contentTone, newTone }, { 2, contentBass, hBass } };
        p = keep::preview (active, succ, now);
        REQUIRE (p.kept() == 1);
        auto later = now;
        later.push_back ({ 3, sv::xxh3_128 ("new.wav", 7), sv::xxh3_128 ("new pcm", 7) });
        CHECK (keep::apply (p, true, active, succ, later).error().code == "stale_preview");
        CHECK (db->scalarInt ("SELECT count(*) FROM near_duplicate_decisions") == 1);
    }
    CHECK (db->checkIntegrity (false).ok);
}
