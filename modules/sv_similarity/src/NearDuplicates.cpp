#include "sv/similarity/NearDuplicates.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include <utility>

namespace sv::similarity {

namespace {

using HashPair = std::pair<Hash128, Hash128>;

struct HashLess
{
    bool operator() (const Hash128& a, const Hash128& b) const { return a.bytes < b.bytes; }
    bool operator() (const HashPair& a, const HashPair& b) const
    {
        return a.first.bytes != b.first.bytes ? a.first.bytes < b.first.bytes : a.second.bytes < b.second.bytes;
    }
};

HashPair ordered (const Hash128& a, const Hash128& b)
{
    return a.bytes < b.bytes ? HashPair { a, b } : HashPair { b, a };
}

/** True if a should represent a group rather than b. */
bool preferred (const NearSample& a, const NearSample& b)
{
    if (a.lossless != b.lossless) return a.lossless;
    if (a.sampleRate != b.sampleRate) return a.sampleRate > b.sampleRate;
    if (a.bitDepth != b.bitDepth) return a.bitDepth > b.bitDepth;
    if (a.firstSeen != b.firstSeen) return a.firstSeen < b.firstSeen;
    return a.id < b.id;
}

struct Edge
{
    std::optional<double> score;
    Relation relation = Relation::unknown;
    bool confirmed = false;
};

} // namespace

const char* relationName (Relation r)
{
    switch (r)
    {
        case Relation::gain: return "gain";
        case Relation::trim: return "trim";
        case Relation::resample: return "resample";
        case Relation::encoding: return "encoding";
        case Relation::processed: return "processed";
        case Relation::unknown: break;
    }
    return nullptr;
}

bool DurationGate::consistent (double a, double b) const
{
    return std::abs (a - b) <= std::max (slackSeconds, (1.0 - minRatio) * std::max (a, b));
}

Relation inferRelation (const NearSample& a, const NearSample& b, int offsetFrames, double durationA, double durationB,
                        double loudnessDifferenceDb)
{
    if (a.sampleRate != b.sampleRate) return Relation::resample;
    if (a.lossless != b.lossless) return Relation::encoding;
    if (offsetFrames != 0 || std::abs (durationA - durationB) > 0.010) return Relation::trim;
    if (std::abs (loudnessDifferenceDb) >= 0.5) return Relation::gain;
    return Relation::processed;
}

std::vector<NearGroup> groupNearDuplicates (const std::vector<NearSample>& samples, const std::vector<ScoredPair>& pairs,
                                            const std::vector<DecisionRecord>& decisions, const GroupingOptions& options)
{
    std::unordered_map<ItemId, std::size_t> index;
    for (std::size_t i = 0; i < samples.size(); ++i)
        index[samples[i].id] = i;
    std::map<HashPair, PairDecision, HashLess> decided;
    for (const auto& d : decisions)
        decided[ordered (d.audioA, d.audioB)] = d.decision;
    auto decisionFor = [&] (const NearSample& x, const NearSample& y) -> std::optional<PairDecision>
    {
        const auto it = decided.find (ordered (x.audioHash, y.audioHash));
        return it == decided.end() ? std::nullopt : std::optional<PairDecision> (it->second);
    };

    // Edges: verified pairs at or above the threshold, minus "not a duplicate", plus "confirmed".
    std::map<std::pair<ItemId, ItemId>, Edge> edges;
    auto key = [] (ItemId x, ItemId y) { return x < y ? std::make_pair (x, y) : std::make_pair (y, x); };
    for (const auto& p : pairs)
    {
        const auto ia = index.find (p.a), ib = index.find (p.b);
        if (ia == index.end() || ib == index.end() || p.a == p.b)
            continue;
        const auto& sa = samples[ia->second];
        const auto& sb = samples[ib->second];
        if (sa.audioHash == sb.audioHash)
            continue;                                            // audio duplicates are not near duplicates
        const auto d = decisionFor (sa, sb);
        if (d == PairDecision::notDuplicate)
            continue;                                            // your decision wins over any score
        const bool confirmed = d == PairDecision::confirmedDuplicate;
        if (! confirmed && ! (p.score >= options.threshold))
            continue;
        auto& e = edges[key (p.a, p.b)];
        if (! e.score || p.score > *e.score)
        {
            e.score = p.score;
            e.relation = p.relation;
        }
        e.confirmed = e.confirmed || confirmed;
    }
    // Confirmed pairs the candidate search did not produce.
    if (! decided.empty())
    {
        std::map<Hash128, std::vector<std::size_t>, HashLess> byAudio;
        for (std::size_t i = 0; i < samples.size(); ++i)
            byAudio[samples[i].audioHash].push_back (i);
        for (const auto& [hp, decision] : decided)
        {
            if (decision != PairDecision::confirmedDuplicate || hp.first == hp.second)
                continue;
            const auto a = byAudio.find (hp.first), b = byAudio.find (hp.second);
            if (a == byAudio.end() || b == byAudio.end())
                continue;
            for (auto i : a->second)
                for (auto j : b->second)
                    edges[key (samples[i].id, samples[j].id)].confirmed = true;
        }
    }

    std::unordered_map<ItemId, std::vector<std::pair<ItemId, const Edge*>>> neighbours;
    for (const auto& [k, e] : edges)
    {
        neighbours[k.first].push_back ({ k.second, &e });
        neighbours[k.second].push_back ({ k.first, &e });
    }

    std::vector<std::size_t> order (samples.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::sort (order.begin(), order.end(), [&] (std::size_t x, std::size_t y) { return preferred (samples[x], samples[y]); });

    std::unordered_map<ItemId, bool> assigned;
    std::vector<NearGroup> groups;
    for (auto i : order)
    {
        const auto& s = samples[i];
        if (assigned[s.id])
            continue;
        const auto it = neighbours.find (s.id);
        if (it == neighbours.end())
            continue;
        NearGroup g;
        g.representative = s.id;
        for (const auto& [other, e] : it->second)
            if (! assigned[other])
                g.members.push_back ({ other, e->score, e->relation, e->confirmed });
        if (g.members.empty())
            continue;
        std::sort (g.members.begin(), g.members.end(), [] (const NearMember& x, const NearMember& y) { return x.id < y.id; });
        assigned[s.id] = true;
        for (const auto& m : g.members)
            assigned[m.id] = true;
        groups.push_back (std::move (g));
    }
    return groups;
}

} // namespace sv::similarity
