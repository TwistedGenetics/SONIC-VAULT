// D-46 inputs and preview over the library database (Stream E). Read-only: see KeepDecisionsDb.h.
#include "sv/similarity_service/KeepDecisionsDb.h"

#include "sv/db/Database.h"

#include <cstring>

namespace sv::similarity::service {

namespace {

Hash128 fromArray (const std::array<std::uint8_t, 16>& a)
{
    Hash128 h;
    std::memcpy (h.bytes.data(), a.data(), 16);
    return h;
}

Hash128 fromBlob (const std::vector<std::uint8_t>& b)
{
    Hash128 h;
    if (b.size() == 16)
        std::memcpy (h.bytes.data(), b.data(), 16);
    return h;
}

} // namespace

keep::Succession toKeepSuccession (const library::AudioHashSuccession& s)
{
    keep::Succession k;
    k.id = s.id;
    k.sampleId = s.sampleId;
    k.contentHash = fromArray (s.contentHash);
    k.oldAudio = fromArray (s.oldAudioHash);
    k.newAudio = fromArray (s.newAudioHash);
    k.oldHashMethod = s.oldHashMethod;
    k.newHashMethod = s.newHashMethod;
    k.oldDecoder = s.oldDecoder;
    k.newDecoder = s.newDecoder;
    k.evidence = keep::evidenceFromId (s.evidence).value_or (keep::Evidence::notChecked);
    return k;
}

KeepInputs readKeepInputs (db::Database& db)
{
    KeepInputs in;
    in.recordsSuccessions = library::recordsAudioHashSuccessions (db);
    {
        auto q = db.prepare ("SELECT id, audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at, carried_from"
                             " FROM near_duplicate_decisions WHERE ended_at IS NULL ORDER BY id");
        while (q.step())
        {
            keep::Decision d;
            d.id = q.int64 (0);
            d.lo = fromBlob (q.blob (1));
            d.hi = fromBlob (q.blob (2));
            d.decision = q.text (3);
            d.suggestedBy = q.text (4);
            d.score = q.optReal (5);
            d.decidedAt = q.text (6);
            d.carriedFrom = q.optInt (7);
            in.active.push_back (std::move (d));
        }
    }
    for (const auto& s : library::audioHashSuccessions (db, 0))
        in.successions.push_back (toKeepSuccession (s));
    {
        auto q = db.prepare ("SELECT id, content_hash, audio_hash FROM sample_files WHERE content_hash IS NOT NULL AND audio_hash IS NOT NULL ORDER BY id");
        while (q.step())
            in.samples.push_back ({ q.int64 (0), fromBlob (q.blob (1)), fromBlob (q.blob (2)) });
    }
    return in;
}

keep::Preview previewKeepDecisions (db::Database& db)
{
    const auto in = readKeepInputs (db);
    return keep::preview (in.active, in.successions, in.samples);
}

} // namespace sv::similarity::service
