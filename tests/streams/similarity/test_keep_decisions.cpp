// "Keep my earlier decisions" after a decoder update (owner decision D-46; keep-decisions/0.1-proto):
// preview, confirmation, stale previews, undo, and every review reason. Generated hashes only.
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/KeepDecisions.h"

#include <algorithm>

using namespace sv::similarity::keep;
using sv::Hash128;

namespace {
Hash128 h (int n)
{
    Hash128 x;
    x.bytes.fill ((std::uint8_t) n);
    return x;
}
Decision decision (std::int64_t id, int a, int b, std::string what = "not_duplicate")
{
    return { id, h (std::min (a, b)), h (std::max (a, b)), std::move (what), "near-duplicate/0.1-proto", 0.97, "2026-12-01T10:00:00Z", std::nullopt };
}
Succession succ (std::int64_t id, std::int64_t sample, int content, int oldA, int newA, Evidence e = Evidence::framesIdentical)
{
    return { id, sample, h (content), h (oldA), h (newA), "sv-pcm-f32le/1", "sv-pcm-f32le/2", "dr_mp3/0.6.39", "dr_mp3/0.6.40", e };
}
SampleNow sample (std::int64_t id, int content, int audio) { return { id, h (content), h (audio) }; }
const Item& only (const Preview& p)
{
    REQUIRE (p.items.size() == 1);
    return p.items.front();
}
} // namespace

TEST_CASE ("keep decisions: proven correspondence is kept, only on confirmation, and undone", "[similarity][keep]")
{
    // Sample 1 (bytes 101) decoded anew: audio 1 -> 11 with bit-identical frames. Sample 2 unchanged (audio 2).
    const std::vector<Decision> active { decision (7, 1, 2) };
    const std::vector<Succession> succs { succ (1, 1, 101, 1, 11) };
    const std::vector<SampleNow> now { sample (1, 101, 11), sample (2, 102, 2) };
    const auto before = std::make_tuple (active, succs.size(), now.size());
    const auto p = preview (active, succs, now);
    CHECK (p.rule == std::string (ruleVersion));
    const auto& i = only (p);
    CHECK (i.outcome == Outcome::keep);
    CHECK (std::string (reasonId (i.reason)) == "frames_identical");
    CHECK (*i.newLo == h (2));                                     // the new pair is stored in byte order
    CHECK (*i.newHi == h (11));
    CHECK (i.successions == std::vector<std::int64_t> { 1 });
    CHECK ((p.kept() == 1 && p.toReview() == 0));

    CHECK (apply (p, false, active, succs, now).error().code == "not_confirmed");
    const auto rows = apply (p, true, active, succs, now).value();
    REQUIRE (rows.size() == 1);
    CHECK (rows[0].carriedFrom == 7);
    CHECK (rows[0].decision == "not_duplicate");
    CHECK (rows[0].decidedAt == "2026-12-01T10:00:00Z");         // your decision's time, not the action's
    CHECK (rows[0].suggestedBy == "near-duplicate/0.1-proto");
    CHECK (*rows[0].score == 0.97);

    // The library changed between preview and confirmation: refused, preview again.
    auto later = now;
    later.push_back (sample (3, 103, 3));
    CHECK (apply (p, true, active, succs, later).error().code == "stale_preview");
    // A preview whose items were altered after it was made (a review item turned into a keep, a new pair
    // changed, an item added) is refused, not trusted.
    auto forged = p;
    forged.items[0].newHi = h (12);
    CHECK (apply (forged, true, active, succs, now).error().code == "stale_preview");
    forged = p;
    forged.items.push_back ({ 99, Outcome::keep, Reason::framesIdentical, h (3), h (4), {} });
    CHECK (apply (forged, true, active, succs, now).error().code == "stale_preview");

    // Recorded: previewing again lists nothing (idempotent); the old row was not ended.
    auto afterApply = active;
    afterApply.push_back ({ 8, h (2), h (11), "not_duplicate", "near-duplicate/0.1-proto", 0.97, "2026-12-01T10:00:00Z", 7 });
    CHECK (preview (afterApply, succs, now).items.empty());

    // Undo: the rows the run recorded that are still active; one you since withdrew is left as it is.
    const auto u = undo ({ 8, 9 }, { 7, 8 });
    CHECK (u.end == std::vector<std::int64_t> { 8 });
    CHECK (u.leftAsTheyAre == std::vector<std::int64_t> { 9 });
    CHECK (std::make_tuple (active, succs.size(), now.size()) == before);   // inputs untouched
}

TEST_CASE ("keep decisions: everything not proven goes to review, nothing is recorded for it", "[similarity][keep]")
{
    const std::vector<Decision> active { decision (7, 1, 2) };
    auto reasonOf = [&] (const std::vector<Decision>& d, const std::vector<Succession>& s, const std::vector<SampleNow>& n)
    {
        const auto p = preview (d, s, n);
        const auto& i = only (p);
        CHECK (i.outcome == Outcome::review);
        CHECK_FALSE (i.newLo.has_value());
        CHECK (apply (p, true, d, s, n).value().empty());
        return std::string (reasonId (i.reason));
    };
    // The decoder's output changed (frames differ), or was not checked.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11, Evidence::framesDiffer) }, { sample (1, 101, 11), sample (2, 102, 2) }) == "earlier_decoding");
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11, Evidence::notChecked) }, { sample (1, 101, 11), sample (2, 102, 2) }) == "earlier_decoding");
    // Two files with the same old audio now decode differently.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11), succ (2, 3, 103, 1, 12) },
                     { sample (1, 101, 11), sample (3, 103, 12), sample (2, 102, 2) }) == "decoder_split");
    // Identity: the file's bytes changed after the succession, or it is not the current decode.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11) }, { sample (1, 199, 11), sample (2, 102, 2) }) == "identity_unverified");
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11) }, { sample (1, 101, 13), sample (2, 102, 2) }) == "identity_unverified");
    // Two old audios lead to one new hash: not a one-to-one correspondence.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11), succ (2, 4, 104, 4, 11) },
                     { sample (1, 101, 11), sample (4, 104, 11), sample (2, 102, 2) }) == "identity_unverified");
    // Identity outranks the other reasons on the other side.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11, Evidence::framesDiffer), succ (2, 2, 102, 2, 12) },
                     { sample (1, 101, 11), sample (2, 199, 12) }) == "identity_unverified");
    // Both sides now decode to the same audio (kind 2 applies from the hashes; your decision conflicts).
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11), succ (2, 2, 102, 2, 11) }, { sample (1, 101, 11), sample (2, 102, 11) }) ==
           "now_audio_identical");
    // ... but if a third, unrelated old audio also leads there, the correspondence is not one-to-one.
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11), succ (2, 2, 102, 2, 11), succ (3, 4, 104, 4, 11) },
                     { sample (1, 101, 11), sample (2, 102, 11), sample (4, 104, 11) }) == "identity_unverified");
    // One side decoded anew, the other's file changed (its old audio is gone, with no succession).
    CHECK (reasonOf (active, { succ (1, 1, 101, 1, 11) }, { sample (1, 101, 11), sample (2, 150, 20) }) == "source_changed");
    // You already decided the new pair: the same way, or differently.
    auto both = active;
    both.push_back (decision (9, 11, 2));
    CHECK (reasonOf (both, { succ (1, 1, 101, 1, 11) }, { sample (1, 101, 11), sample (2, 102, 2) }) == "already_decided");
    both.back().decision = "confirmed_duplicate";
    CHECK (reasonOf (both, { succ (1, 1, 101, 1, 11) }, { sample (1, 101, 11), sample (2, 102, 2) }) == "conflicting_decision");
}

TEST_CASE ("keep decisions: offline copies, untouched decisions, collisions and the digest", "[similarity][keep]")
{
    // Sample 1 re-decoded; sample 3, an offline copy with the same audio 1, not yet. The decision is kept
    // for the new pair, and the old one still applies to the offline copy (nothing is ended).
    const std::vector<Decision> active { decision (7, 1, 2), decision (8, 5, 6) };
    const std::vector<Succession> succs { succ (1, 1, 101, 1, 11) };
    const std::vector<SampleNow> now { sample (1, 101, 11), sample (3, 103, 1), sample (2, 102, 2), sample (5, 105, 5), sample (6, 106, 60) };
    const auto p = preview (active, succs, now);
    const auto& i = only (p);                                    // decision 8 has no side decoded anew: not listed
    CHECK (i.decisionId == 7);
    CHECK (i.outcome == Outcome::keep);

    // Two decisions that would lead to one new pair: neither is kept.
    const std::vector<Decision> two { decision (7, 1, 2), decision (8, 1, 3) };
    const std::vector<Succession> s2 { succ (1, 1, 101, 1, 11), succ (2, 3, 103, 3, 2) };
    const auto q = preview (two, s2, { sample (1, 101, 11), sample (2, 102, 2), sample (3, 103, 2) });
    // sample 3 now has audio 2 as well: decision 8's sides become (11, 2), the same pair as decision 7's.
    REQUIRE (q.items.size() == 2);
    for (const auto& it : q.items)
    {
        CHECK (it.outcome == Outcome::review);
        CHECK (std::string (reasonId (it.reason)) == "conflicting_decision");
    }

    // The digest does not depend on the order of the inputs, and changes with any of them.
    auto rev = now;
    std::reverse (rev.begin(), rev.end());
    CHECK (inputDigest (active, succs, now) == inputDigest (active, succs, rev));
    auto other = succs;
    other[0].evidence = Evidence::framesDiffer;
    CHECK_FALSE (inputDigest (active, succs, now) == inputDigest (active, other, now));
    CHECK (evidenceFromId ("frames_identical") == Evidence::framesIdentical);
    CHECK_FALSE (evidenceFromId ("maybe").has_value());
    CHECK (std::string (outcomeId (Outcome::keep)) == "keep");
}
