// The four kinds (exact file, audio-identical, near duplicate, musically similar) stay apart, and the
// invariant that nothing in sv_similarity deletes, moves, renames or merges anything (Independent
// Review 01). Independent references: hand-built evidence, and a scan of the module's own sources.
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/Kinds.h"
#include "sv/similarity/NearDuplicates.h"

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace sv::similarity;

namespace {
sv::Hash128 h (int n)
{
    sv::Hash128 x;
    x.bytes.fill ((std::uint8_t) n);
    return x;
}
} // namespace

TEST_CASE ("kinds: each pair gets at most one kind, the most specific one", "[similarity][kinds]")
{
    PairEvidence e;
    e.contentA = h (1); e.contentB = h (1);
    e.audioA = h (9); e.audioB = h (9);
    e.fingerprintScore = 1.0;
    e.embeddingCosine = 1.0;
    CHECK (classifyPair (e) == SameSoundKind::exactFile);
    e.contentB = h (2);                                          // other bytes, same decoded audio
    CHECK (classifyPair (e) == SameSoundKind::audioIdentical);
    e.audioB = h (8);                                            // other audio, verified fingerprint
    CHECK (classifyPair (e) == SameSoundKind::nearDuplicate);
    e.fingerprintScore = 0.80;                                   // below the near-duplicate threshold
    CHECK (classifyPair (e) == SameSoundKind::musicallySimilar);
    e.embeddingCosine = 0.5;
    CHECK_FALSE (classifyPair (e).has_value());
}

TEST_CASE ("kinds: evidence of one kind never makes another", "[similarity][kinds]")
{
    // An embedding alone, however close, never makes a near duplicate (it only proposes candidates).
    PairEvidence emb;
    emb.embeddingCosine = 0.9999;
    CHECK (classifyPair (emb) == SameSoundKind::musicallySimilar);
    // A fingerprint score below the threshold is not "musically similar" either.
    PairEvidence fp;
    fp.fingerprintScore = 0.87;
    CHECK_FALSE (classifyPair (fp).has_value());
    // Without hashes (not yet decoded), hash kinds are never assumed.
    PairEvidence none;
    CHECK_FALSE (classifyPair (none).has_value());
    PairEvidence oneSided;
    oneSided.contentA = h (1);
    CHECK_FALSE (classifyPair (oneSided).has_value());
}

TEST_CASE ("kinds: storage and labels never blur them", "[similarity][kinds]")
{
    CHECK (std::string (duplicateGroupKind (SameSoundKind::exactFile)) == "exact");
    CHECK (std::string (duplicateGroupKind (SameSoundKind::audioIdentical)) == "audio");
    CHECK (std::string (duplicateGroupKind (SameSoundKind::nearDuplicate)) == "near");
    CHECK (duplicateGroupKind (SameSoundKind::musicallySimilar) == nullptr);   // never a duplicate group
    std::set<std::string> labels;
    for (auto k : { SameSoundKind::exactFile, SameSoundKind::audioIdentical, SameSoundKind::nearDuplicate, SameSoundKind::musicallySimilar })
        labels.insert (proposedLabel (k));
    CHECK (labels.size() == 4);
}

TEST_CASE ("invariant: grouping is a pure suggestion; it changes and merges nothing", "[similarity][kinds][invariant]")
{
    const std::vector<NearSample> samples { { 1, h (1), true, 44100, 24, 1 }, { 2, h (2), true, 48000, 24, 2 },
                                            { 3, h (3), false, 44100, 0, 3 }, { 4, h (4), true, 44100, 16, 4 },
                                            { 5, h (4), true, 44100, 16, 5 } };   // 4 and 5: same audio
    const std::vector<ScoredPair> pairs { { 1, 2, 0.95 }, { 2, 3, 0.91 }, { 3, 4, 0.99 }, { 4, 5, 1.0 } };
    const std::vector<DecisionRecord> decisions { { h (1), h (3), PairDecision::notDuplicate } };
    const auto samplesBefore = samples;
    const auto pairsBefore = pairs;
    const auto groups = groupNearDuplicates (samples, pairs, decisions, {});
    // Inputs are unchanged: nothing is removed, merged or rewritten.
    REQUIRE (samples.size() == samplesBefore.size());
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        CHECK (samples[i].id == samplesBefore[i].id);
        CHECK (samples[i].audioHash == samplesBefore[i].audioHash);
    }
    REQUIRE (pairs.size() == pairsBefore.size());
    for (std::size_t i = 0; i < pairs.size(); ++i)
        CHECK ((pairs[i].a == pairsBefore[i].a && pairs[i].b == pairsBefore[i].b && pairs[i].score == pairsBefore[i].score));
    // Every grouped id is a library sample; each sample is in at most one group; no group holds two
    // samples with the same audio (that is an audio duplicate, kept apart).
    std::set<ItemId> known, seen;
    for (const auto& s : samples)
        known.insert (s.id);
    for (const auto& g : groups)
    {
        std::set<std::string> audio;
        auto visit = [&] (ItemId id)
        {
            CHECK (known.count (id) == 1);
            CHECK (seen.insert (id).second);
            for (const auto& s : samples)
                if (s.id == id)
                    CHECK (audio.insert (s.audioHash.hex()).second);
        };
        visit (g.representative);
        for (const auto& m : g.members)
            visit (m.id);
    }
}

TEST_CASE ("invariant: sv_similarity contains no deletion, rename or database write", "[similarity][kinds][invariant]")
{
    // A source scan, so a later change that adds one fails here and is reviewed. The module's only file
    // write is VectorStore::save to a cache path the caller gives; it links sv_core only (no sv_db).
    const auto root = std::filesystem::path (SV_SOURCE_DIR) / "modules" / "sv_similarity";
    REQUIRE (std::filesystem::exists (root));
    const char* forbidden[] = { "filesystem::remove", "remove_all", "unlink", "rename", "DELETE FROM", "UPDATE sample_files",
                                "sqlite3_", "sv/db/", "sv_files" };
    int files = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator (root))
    {
        if (! entry.is_regular_file())
            continue;
        const auto ext = entry.path().extension().string();
        if (ext != ".h" && ext != ".cpp" && ext != ".cmake")
            continue;
        std::ifstream in (entry.path(), std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const auto text = ss.str();
        ++files;
        for (const char* token : forbidden)
        {
            INFO (entry.path().string() << " contains " << token);
            CHECK (text.find (token) == std::string::npos);
        }
    }
    CHECK (files >= 10);
}
