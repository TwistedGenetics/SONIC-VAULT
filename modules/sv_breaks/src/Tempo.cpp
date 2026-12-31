#include "sv/breaks/Tempo.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace sv::breaks {

namespace {
constexpr std::int64_t typedParts = 10000;

Result<Tempo> checked (Tempo t)
{
    if (less (t.bpm, Fraction { minBpm, 1 }) || less (Fraction { maxBpm, 1 }, t.bpm))
        return Error { errc::badTempo, "The tempo would be " + bpmText (t.bpm) + " BPM. It must be between " + std::to_string (minBpm) + " and "
                                       + std::to_string (maxBpm) + "." };
    return t;
}
} // namespace

const char* tempoOriginName (TempoOrigin o)
{
    switch (o)
    {
        case TempoOrigin::source: return "source";
        case TempoOrigin::typed: return "typed";
        case TempoOrigin::project: return "project";
    }
    return "?";
}

Result<void> checkRegion (const SourceRegion& r)
{
    if (r.sampleRate < minRate || r.sampleRate > maxRate)
        return Error { errc::badRegion, "A sample rate of " + std::to_string (r.sampleRate) + " Hz is outside " + std::to_string (minRate) + " to " + std::to_string (maxRate) + "." };
    if (r.start < 0 || r.end > r.sourceFrames) return Error { errc::badRegion, "The selected part lies outside the source." };
    if (r.end <= r.start) return Error { errc::badRegion, "The selected part is empty." };
    return {};
}

Result<Tempo> tempoFromBars (const SourceRegion& region, int bars)
{
    if (auto ok = checkRegion (region); ! ok) return ok.error();
    if (bars < minBars || bars > maxBars)
        return Error { errc::badBars, "The number of bars must be " + std::to_string (minBars) + " to " + std::to_string (maxBars) + "." };
    const auto bpm = fraction ((std::int64_t) 60 * beatsPerBar * bars * region.sampleRate, region.length());
    Tempo t;
    t.bpm = *bpm;                                               // both numbers are positive: checked above
    t.origin = TempoOrigin::source;
    t.bars = bars;
    return checked (std::move (t));
}

Result<Tempo> typedTempo (std::string_view text)
{
    const Error bad { errc::badTempo, "“" + std::string (text) + "” is not a tempo. Type a number such as 170 or 174.25." };
    const auto point = text.find ('.');
    const auto whole = text.substr (0, point);
    const auto part = point == std::string_view::npos ? std::string_view() : text.substr (point + 1);
    auto digits = [] (std::string_view s) { return std::all_of (s.begin(), s.end(), [] (char c) { return c >= '0' && c <= '9'; }); };
    if (whole.empty() || whole.size() > 6 || ! digits (whole) || ! digits (part) || (point != std::string_view::npos && part.empty())) return bad;
    if (part.size() > 4) return Error { errc::badTempo, "A tempo can have at most four places after the point." };
    std::int64_t n = 0;
    for (char c : whole) n = n * 10 + (c - '0');
    for (std::size_t i = 0; i < 4; ++i) n = n * 10 + (i < part.size() ? part[i] - '0' : 0);
    Tempo t;
    t.bpm = *fraction (n, typedParts);
    t.origin = TempoOrigin::typed;
    return checked (std::move (t));
}

Result<Tempo> projectTempo (const contracts::NodeInfo& node)
{
    if (node.kind != contracts::NodeKind::songProject) return Error { errc::noProjectTempo, "“" + node.name + "” is not a song project." };
    if (! node.tempoBpm) return Error { errc::noProjectTempo, "The song project “" + node.name + "” has no tempo." };
    if (! std::isfinite (*node.tempoBpm) || *node.tempoBpm < 0 || *node.tempoBpm > 1.0e6)
        return Error { errc::badTempo, "The song project “" + node.name + "” has an unusable tempo." };
    Tempo t;
    t.bpm = *fraction ((std::int64_t) std::llround (*node.tempoBpm * (double) typedParts), typedParts);
    t.origin = TempoOrigin::project;
    t.project = ProjectRef { node.id, node.uuid, node.name };
    return checked (std::move (t));
}

std::optional<Tempo> ProjectTempos::only() const
{
    if (tempos.empty()) return std::nullopt;
    for (const auto& t : tempos) if (! (t.bpm == tempos.front().bpm)) return std::nullopt;
    return tempos.front();
}

Result<ProjectTempos> projectTemposOf (const contracts::CollectionStore& store, const std::vector<contracts::ItemRef>& items)
{
    using contracts::NodeKind;
    struct Place { contracts::NodeId node; std::optional<contracts::NodeInfo> project; };
    ProjectTempos out;
    std::set<contracts::NodeId> seen, found;
    std::vector<Place> open;                                    // depth first, in the tree's order
    auto children = [&] (std::optional<contracts::NodeId> parent, const std::optional<contracts::NodeInfo>& project) -> Result<void>
    {
        auto c = store.children (parent);
        if (! c) return c.error();
        for (auto it = c->rbegin(); it != c->rend(); ++it) open.push_back ({ *it, project });
        return {};
    };
    if (auto ok = children (std::nullopt, std::nullopt); ! ok) return ok.error();
    while (! open.empty())
    {
        auto place = std::move (open.back());
        open.pop_back();
        if (! seen.insert (place.node).second) continue;
        auto info = store.info (place.node);
        if (! info) return info.error();
        if (info->kind == NodeKind::smartFolder) continue;
        if (info->kind == NodeKind::songProject) place.project = *info;
        if (place.project && ! found.count (place.project->id))
        {
            auto held = store.items (place.node);
            if (! held) return held.error();
            if (std::any_of (held->begin(), held->end(), [&] (const auto& i) { return std::find (items.begin(), items.end(), i) != items.end(); }))
            {
                found.insert (place.project->id);
                if (! place.project->tempoBpm) out.withoutTempo.push_back ({ place.project->id, place.project->uuid, place.project->name });
                else if (auto t = projectTempo (*place.project); t) out.tempos.push_back (std::move (*t));
                else return t.error();
            }
        }
        if (auto ok = children (place.node, place.project); ! ok) return ok.error();
    }
    return out;
}

std::optional<Fraction> framesPerBeat (const Tempo& t, int sampleRate)
{
    if (sampleRate < minRate || sampleRate > maxRate) return std::nullopt;
    return over (Fraction { (std::int64_t) 60 * sampleRate, 1 }, t.bpm);
}

std::string bpmText (Fraction bpm, int places)
{
    places = std::clamp (places, 0, 4);
    std::int64_t scale = 1;
    for (int i = 0; i < places; ++i) scale *= 10;
    const auto n = roundedTimes (scale, bpm, Rounding::halfUp).value_or (0);
    std::string out = std::to_string (n / scale);
    if (places == 0) return out;
    const auto part = std::to_string (n % scale);
    return out + "." + std::string ((std::size_t) places - part.size(), '0') + part;
}

} // namespace sv::breaks
