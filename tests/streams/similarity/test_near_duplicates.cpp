// Near-duplicate grouping (Stream E): star groups without chaining, audio duplicates excluded, your
// pair decisions win over scores, deterministic representatives.
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/NearDuplicates.h"

#include <algorithm>
#include <string>

using namespace sv::similarity;

namespace {
sv::Hash128 h (int n)
{
    sv::Hash128 x;
    x.bytes.fill ((std::uint8_t) n);
    return x;
}
NearSample s (ItemId id, int audio, bool lossless = true, int rate = 44100, int bits = 24, std::int64_t seen = 0)
{
    return { id, h (audio), lossless, rate, bits, seen == 0 ? id : seen };
}
std::vector<ItemId> memberIds (const NearGroup& g)
{
    std::vector<ItemId> out;
    for (const auto& m : g.members)
        out.push_back (m.id);
    return out;
}
} // namespace

TEST_CASE ("near duplicates: star groups, no chaining, best representative", "[similarity][neardup]")
{
    // 1 ~ 2 and 2 ~ 3 but 1 !~ 3: 2 is the best (lossless 48 kHz), so {2: 1, 3}; then 4 ~ 5.
    const std::vector<NearSample> samples { s (1, 1, true, 44100), s (2, 2, true, 48000), s (3, 3, false, 44100, 0),
                                            s (4, 4), s (5, 5), s (6, 6) };
    const std::vector<ScoredPair> pairs { { 1, 2, 0.95, Relation::resample }, { 2, 3, 0.91, Relation::encoding }, { 4, 5, 0.99 },
                                          { 5, 6, 0.50 } };
    const auto g = groupNearDuplicates (samples, pairs, {}, {});
    REQUIRE (g.size() == 2);
    CHECK (g[0].representative == 2);
    CHECK (memberIds (g[0]) == std::vector<ItemId> { 1, 3 });
    CHECK (g[0].members[0].relation == Relation::resample);
    CHECK (*g[0].members[1].score == 0.91);
    CHECK (g[1].representative == 4);                                         // seen first among equals
    CHECK (memberIds (g[1]) == std::vector<ItemId> { 5 });                    // 6 is below the threshold
}

TEST_CASE ("near duplicates: a chain is not merged through a member", "[similarity][neardup]")
{
    // 10 is the representative; 11 ~ 10; 12 ~ 11 only. 12 is not in 10's group (verified only against 11).
    const std::vector<NearSample> samples { s (10, 10, true, 96000), s (11, 11), s (12, 12) };
    const auto g = groupNearDuplicates (samples, { { 10, 11, 0.97 }, { 11, 12, 0.97 } }, {}, {});
    REQUIRE (g.size() == 1);
    CHECK (g[0].representative == 10);
    CHECK (memberIds (g[0]) == std::vector<ItemId> { 11 });
}

TEST_CASE ("near duplicates: audio duplicates are never near duplicates", "[similarity][neardup]")
{
    const std::vector<NearSample> samples { s (1, 7), s (2, 7) };              // same audio hash
    CHECK (groupNearDuplicates (samples, { { 1, 2, 1.0 } }, {}, {}).empty());
}

TEST_CASE ("near duplicates: your decisions win over scores", "[similarity][neardup]")
{
    const std::vector<NearSample> samples { s (1, 1), s (2, 2), s (3, 3), s (4, 4) };
    const std::vector<ScoredPair> pairs { { 1, 2, 0.99 }, { 1, 3, 0.60 } };
    // "Not a duplicate" removes a high-scoring pair; "confirmed" keeps a low-scoring one, and adds a pair
    // the candidate search never found (1, 4). Order of the hashes in a decision does not matter.
    const std::vector<DecisionRecord> decisions { { h (2), h (1), PairDecision::notDuplicate },
                                                  { h (1), h (3), PairDecision::confirmedDuplicate },
                                                  { h (4), h (1), PairDecision::confirmedDuplicate } };
    const auto g = groupNearDuplicates (samples, pairs, decisions, {});
    REQUIRE (g.size() == 1);
    CHECK (g[0].representative == 1);
    CHECK (memberIds (g[0]) == std::vector<ItemId> { 3, 4 });
    CHECK (g[0].members[0].confirmedByUser);
    CHECK (*g[0].members[0].score == 0.60);
    CHECK_FALSE (g[0].members[1].score.has_value());                         // confirmed, never scored
    // Without the decisions, the automatic result differs: {1: 2}.
    const auto auto_ = groupNearDuplicates (samples, pairs, {}, {});
    REQUIRE (auto_.size() == 1);
    CHECK (memberIds (auto_[0]) == std::vector<ItemId> { 2 });
}

TEST_CASE ("near duplicates: decisions follow the audio, not the sample row", "[similarity][neardup]")
{
    // The same audio under a new sample id (moved or relinked file) keeps the decision.
    const std::vector<NearSample> samples { s (100, 1), s (200, 2) };
    const std::vector<DecisionRecord> d { { h (1), h (2), PairDecision::notDuplicate } };
    CHECK (groupNearDuplicates (samples, { { 100, 200, 0.99 } }, d, {}).empty());
    // Changed audio (new audio hash) no longer matches the decision.
    const std::vector<NearSample> changed { s (100, 1), s (200, 3) };
    CHECK (groupNearDuplicates (changed, { { 100, 200, 0.99 } }, d, {}).size() == 1);
}

TEST_CASE ("near duplicates: relation inference", "[similarity][neardup]")
{
    const auto a = s (1, 1, true, 44100), b48 = s (2, 2, true, 48000), lossy = s (3, 3, false, 44100, 0), same = s (4, 4, true, 44100);
    CHECK (inferRelation (a, b48, 0, 1.0, 1.0) == Relation::resample);
    CHECK (inferRelation (a, lossy, 0, 1.0, 1.0) == Relation::encoding);
    CHECK (inferRelation (a, same, 3, 1.0, 1.0) == Relation::trim);
    CHECK (inferRelation (a, same, 0, 1.0, 0.8) == Relation::trim);
    CHECK (inferRelation (a, same, 0, 1.0, 1.0, -6.0) == Relation::gain);
    CHECK (inferRelation (a, same, 0, 1.0, 1.0, 0.1) == Relation::processed);
    CHECK (relationName (Relation::unknown) == nullptr);
    CHECK (std::string (relationName (Relation::encoding)) == "encoding");
}

TEST_CASE ("near-duplicate/0.2-proto's duration gate: a relative bound with an absolute slack", "[similarity][near][v02]")
{
    // Independent reference: the formula of NEAR-DUPLICATE-0.2-PROTOCOL.md worked by hand.
    const DurationGate g { 0.7, 0.1 };
    CHECK (std::string (DurationGate::method) == "near-duplicate/0.2-proto");
    CHECK (g.consistent (2.0, 2.0));
    CHECK (g.consistent (2.0, 1.45));          // 0.55 <= 0.3 * 2.0 = 0.6
    CHECK_FALSE (g.consistent (2.0, 1.35));    // 0.65 > 0.6
    CHECK (g.consistent (0.05, 0.14));         // short: the 0.1 s slack covers encoder padding
    CHECK_FALSE (g.consistent (0.05, 0.16));
    CHECK (g.consistent (1.35, 2.0) == g.consistent (2.0, 1.35));   // symmetric
}
