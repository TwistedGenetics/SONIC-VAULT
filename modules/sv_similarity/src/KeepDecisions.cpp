#include "sv/similarity/KeepDecisions.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace sv::similarity::keep {

namespace {

bool less (const Hash128& a, const Hash128& b) { return a.bytes < b.bytes; }
struct HashLess { bool operator() (const Hash128& a, const Hash128& b) const { return less (a, b); } };
using PairKey = std::pair<std::array<std::uint8_t, 16>, std::array<std::uint8_t, 16>>;
PairKey pairOf (const Hash128& a, const Hash128& b) { return less (a, b) ? PairKey { a.bytes, b.bytes } : PairKey { b.bytes, a.bytes }; }

// A changed side: the outcome for one old audio hash.
struct Side
{
    std::optional<Reason> reason;
    Hash128 now;                                   // the hash this side has after the update
    std::vector<std::int64_t> successions;
};

void put (Xxh3Stream& s, std::int64_t v) { s.update (&v, sizeof v); }
void put (Xxh3Stream& s, const Hash128& h) { s.update (h.bytes.data(), h.bytes.size()); }
void put (Xxh3Stream& s, const std::string& t)
{
    put (s, (std::int64_t) t.size());
    s.update (t.data(), t.size());
}

} // namespace

std::size_t Preview::kept() const { return (std::size_t) std::count_if (items.begin(), items.end(), [] (const Item& i) { return i.outcome == Outcome::keep; }); }
std::size_t Preview::toReview() const { return items.size() - kept(); }

Hash128 inputDigest (const std::vector<Decision>& active, const std::vector<Succession>& successions, const std::vector<SampleNow>& samples)
{
    auto d = active;
    std::sort (d.begin(), d.end(), [] (const Decision& a, const Decision& b) { return a.id < b.id; });
    auto s = successions;
    std::sort (s.begin(), s.end(), [] (const Succession& a, const Succession& b) { return a.id < b.id; });
    auto m = samples;
    std::sort (m.begin(), m.end(), [] (const SampleNow& a, const SampleNow& b) { return a.id < b.id; });
    Xxh3Stream x;
    x.update (ruleVersion, std::char_traits<char>::length (ruleVersion));
    put (x, (std::int64_t) d.size());
    for (const auto& e : d)
    {
        put (x, e.id);
        put (x, e.lo);
        put (x, e.hi);
        put (x, e.decision);
        put (x, e.suggestedBy);
        put (x, e.score ? (std::int64_t) 1 : (std::int64_t) 0);
        if (e.score)
            x.update (&*e.score, sizeof (double));
        put (x, e.decidedAt);
        put (x, e.carriedFrom ? *e.carriedFrom : (std::int64_t) -1);
    }
    put (x, (std::int64_t) s.size());
    for (const auto& e : s)
    {
        put (x, e.id);
        put (x, e.sampleId);
        put (x, e.contentHash);
        put (x, e.oldAudio);
        put (x, e.newAudio);
        put (x, e.oldHashMethod);
        put (x, e.newHashMethod);
        put (x, e.oldDecoder);
        put (x, e.newDecoder);
        put (x, (std::int64_t) e.evidence);
    }
    put (x, (std::int64_t) m.size());
    for (const auto& e : m)
    {
        put (x, e.id);
        put (x, e.contentHash);
        put (x, e.audioHash);
    }
    return x.digest();
}

Preview preview (const std::vector<Decision>& active, const std::vector<Succession>& successions, const std::vector<SampleNow>& samples)
{
    Preview out;
    out.inputDigest = inputDigest (active, successions, samples);
    std::map<std::int64_t, const SampleNow*> sampleById;
    std::set<Hash128, HashLess> current;
    for (const auto& s : samples)
    {
        sampleById[s.id] = &s;
        current.insert (s.audioHash);
    }
    std::map<Hash128, std::vector<const Succession*>, HashLess> byOld;
    std::map<Hash128, std::set<Hash128, HashLess>, HashLess> oldsOfNew;
    for (const auto& s : successions)
    {
        byOld[s.oldAudio].push_back (&s);
        oldsOfNew[s.newAudio].insert (s.oldAudio);
    }
    std::map<PairKey, const Decision*> activeByPair;
    for (const auto& d : active)
        activeByPair[pairOf (d.lo, d.hi)] = &d;
    std::set<std::int64_t> alreadyKept;
    for (const auto& d : active)
        if (d.carriedFrom)
            alreadyKept.insert (*d.carriedFrom);

    // other: the decision's other side. Its old hash leading to the same new hash is not a broken
    // correspondence but both sides now decoding alike (now_audio_identical, decided below).
    auto sideOf = [&] (const Hash128& old, const Hash128& other) -> std::optional<Side>
    {
        const auto it = byOld.find (old);
        if (it == byOld.end())
        {
            if (current.count (old))
                return std::nullopt;                                     // unchanged side
            Side s;
            s.reason = Reason::sourceChanged;
            s.now = old;
            return s;
        }
        Side s;
        std::set<Hash128, HashLess> news;
        bool identity = true, frames = true;
        for (const auto* x : it->second)
        {
            s.successions.push_back (x->id);
            news.insert (x->newAudio);
            const auto smp = sampleById.find (x->sampleId);
            if (smp == sampleById.end() || ! (smp->second->contentHash == x->contentHash) || ! (smp->second->audioHash == x->newAudio))
                identity = false;                                        // bytes changed since, or not the current decode
            for (const auto& o : oldsOfNew[x->newAudio])
                if (! (o == old) && ! (o == other))
                    identity = false;                                    // another old audio leads to this new one: not one-to-one
            if (x->evidence != Evidence::framesIdentical)
                frames = false;
        }
        std::sort (s.successions.begin(), s.successions.end());
        s.now = *news.begin();
        if (! identity)
            s.reason = Reason::identityUnverified;
        else if (news.size() > 1)
            s.reason = Reason::decoderSplit;
        else if (! frames)
            s.reason = Reason::earlierDecoding;
        return s;
    };

    auto rank = [] (Reason r)
    {
        switch (r)
        {
            case Reason::identityUnverified: return 0;
            case Reason::decoderSplit: return 1;
            case Reason::earlierDecoding: return 2;
            case Reason::sourceChanged: return 3;
            default: return 4;
        }
    };

    std::vector<const Decision*> order;
    for (const auto& d : active)
        order.push_back (&d);
    std::sort (order.begin(), order.end(), [] (const Decision* a, const Decision* b) { return a->id < b->id; });
    std::map<PairKey, int> keepTargets;
    for (const auto* d : order)
    {
        if (alreadyKept.count (d->id))
            continue;                                                    // an earlier run kept it
        const auto a = sideOf (d->lo, d->hi), b = sideOf (d->hi, d->lo);
        // Listed only if a side was decoded anew. A side with a succession whose old hash some sample still
        // has (not yet re-decoded, an offline drive) is fine; "no sample at the old hash and no succession"
        // is source_changed, and on its own (no side decoded anew) it is D-27's lapse, not this action's.
        const bool touched = (a && ! a->successions.empty()) || (b && ! b->successions.empty());
        if (! touched)
            continue;
        Item item;
        item.decisionId = d->id;
        for (const auto* s : { &a, &b })
            if (*s)
                item.successions.insert (item.successions.end(), (*s)->successions.begin(), (*s)->successions.end());
        std::optional<Reason> reason;
        for (const auto* s : { &a, &b })
            if (*s && (*s)->reason && (! reason || rank (*(*s)->reason) < rank (*reason)))
                reason = (*s)->reason;
        const Hash128 na = a ? a->now : d->lo, nb = b ? b->now : d->hi;
        if (! reason && na == nb)
            reason = Reason::nowAudioIdentical;
        if (! reason)
        {
            const auto existing = activeByPair.find (pairOf (na, nb));
            if (existing != activeByPair.end())
                reason = existing->second->decision == d->decision ? Reason::alreadyDecided : Reason::conflictingDecision;
        }
        if (reason)
        {
            item.outcome = Outcome::review;
            item.reason = *reason;
        }
        else
        {
            item.outcome = Outcome::keep;
            item.reason = Reason::framesIdentical;
            item.newLo = less (na, nb) ? na : nb;
            item.newHi = less (na, nb) ? nb : na;
            ++keepTargets[pairOf (na, nb)];
        }
        out.items.push_back (std::move (item));
    }
    // Several decisions leading to one new pair: none is kept, all are for you to review.
    for (auto& i : out.items)
        if (i.outcome == Outcome::keep && keepTargets[pairOf (*i.newLo, *i.newHi)] > 1)
        {
            i.outcome = Outcome::review;
            i.reason = Reason::conflictingDecision;
            i.newLo.reset();
            i.newHi.reset();
        }
    return out;
}

sv::Result<std::vector<NewDecision>> apply (const Preview& shown, bool confirmed, const std::vector<Decision>& active,
                                            const std::vector<Succession>& successions, const std::vector<SampleNow>& samples)
{
    using R = sv::Result<std::vector<NewDecision>>;
    if (! confirmed)
        return R::failure ("not_confirmed", "keeping earlier decisions needs your confirmation of the preview");
    if (! (inputDigest (active, successions, samples) == shown.inputDigest) || shown.rule != ruleVersion)
        return R::failure ("stale_preview", "the library changed since the preview; preview again");
    // Only what the preview showed is recorded, and only as preview() computes it from these inputs: a preview
    // whose items were altered (or stored and read back wrongly) is refused rather than trusted.
    const auto now = preview (active, successions, samples);
    auto same = [] (const Item& a, const Item& b)
    {
        return a.decisionId == b.decisionId && a.outcome == b.outcome && a.reason == b.reason && a.newLo == b.newLo
               && a.newHi == b.newHi && a.successions == b.successions;
    };
    if (now.items.size() != shown.items.size() || ! std::equal (now.items.begin(), now.items.end(), shown.items.begin(), same))
        return R::failure ("stale_preview", "the preview does not match its inputs; preview again");
    std::map<std::int64_t, const Decision*> byId;
    for (const auto& d : active)
        byId[d.id] = &d;
    std::vector<NewDecision> rows;
    for (const auto& i : now.items)
    {
        if (i.outcome != Outcome::keep)
            continue;
        const auto* d = byId.at (i.decisionId);                     // present: preview() listed it from `active`
        rows.push_back ({ d->id, *i.newLo, *i.newHi, d->decision, d->suggestedBy, d->decidedAt, d->score });
    }
    return rows;
}

UndoPlan undo (const std::vector<std::int64_t>& recorded, const std::vector<std::int64_t>& activeIds)
{
    const std::set<std::int64_t> act (activeIds.begin(), activeIds.end());
    UndoPlan u;
    for (auto id : recorded)
        (act.count (id) ? u.end : u.leftAsTheyAre).push_back (id);
    return u;
}

const char* outcomeId (Outcome o) noexcept { return o == Outcome::keep ? "keep" : "review"; }

const char* reasonId (Reason r) noexcept
{
    switch (r)
    {
        case Reason::framesIdentical: return "frames_identical";
        case Reason::identityUnverified: return "identity_unverified";
        case Reason::decoderSplit: return "decoder_split";
        case Reason::earlierDecoding: return "earlier_decoding";
        case Reason::sourceChanged: return "source_changed";
        case Reason::nowAudioIdentical: return "now_audio_identical";
        case Reason::conflictingDecision: return "conflicting_decision";
        case Reason::alreadyDecided: return "already_decided";
    }
    return "";
}

std::optional<Evidence> evidenceFromId (std::string_view id) noexcept
{
    if (id == "frames_identical") return Evidence::framesIdentical;
    if (id == "frames_differ") return Evidence::framesDiffer;
    if (id == "not_checked") return Evidence::notChecked;
    return std::nullopt;
}

} // namespace sv::similarity::keep
