#include "sv/export/Kit.h"

#include <algorithm>
#include <map>
#include <set>

namespace sv::exp {

namespace {

/** The kit as a one-node collection, so the ordinary planner plans it. */
class KitStore final : public contracts::CollectionStore
{
public:
    KitStore (std::string name, std::vector<ItemRef> items) : name_ (std::move (name)), items_ (std::move (items)) {}
    Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const override
    {
        if (! parent) return std::vector<NodeId> { root };
        return std::vector<NodeId> {};
    }
    Result<std::vector<ItemRef>> items (NodeId node) const override
    {
        if (node == root) return items_;
        return std::vector<ItemRef> {};
    }
    Result<NodeInfo> info (NodeId node) const override
    {
        if (node != root) return fail (errc::notFound, "no such node in the kit");
        NodeInfo i;
        i.id = root;
        i.uuid = "kit";
        i.kind = NodeKind::packProject;
        i.name = name_;
        return i;
    }
    static constexpr NodeId root { 1 };

private:
    std::string name_;
    std::vector<ItemRef> items_;
};

void validate (const KitSpec& spec, std::vector<KitIssue>& out)
{
    using Sev = KitIssue::Severity;
    if (spec.pads.empty()) out.push_back ({ Sev::error, "empty-kit", "the kit has no pads", std::nullopt });
    if (spec.maxPads && spec.pads.size() > spec.maxPads)
        out.push_back ({ Sev::error, "too-many-pads", std::to_string (spec.pads.size()) + " pads; the target takes " + std::to_string (spec.maxPads), std::nullopt });
    std::map<int, std::size_t> notes;
    for (std::size_t i = 0; i < spec.pads.size(); ++i)
    {
        const auto& pad = spec.pads[i];
        const std::string which = "pad " + std::to_string (i + 1) + (pad.label.empty() ? "" : " (" + pad.label + ")");
        if (pad.note < 0 || pad.note > 127) out.push_back ({ Sev::error, "note-out-of-range", which + ": note " + std::to_string (pad.note) + " is not 0..127", i });
        else if (const auto [it, fresh] = notes.emplace (pad.note, i); ! fresh)
            out.push_back ({ Sev::error, "duplicate-note", which + " plays note " + std::to_string (pad.note) + ", as pad " + std::to_string (it->second + 1) + " does", i });
        if (pad.layers.empty()) { out.push_back ({ Sev::warning, "empty-pad", which + " has no layers; it stays silent", i }); continue; }
        if (spec.maxLayersPerPad && pad.layers.size() > spec.maxLayersPerPad)
            out.push_back ({ Sev::error, "too-many-layers", which + ": " + std::to_string (pad.layers.size()) + " layers; the target takes "
                                                             + std::to_string (spec.maxLayersPerPad), i });
        // Velocity ranges: equal ranges form a round robin (positions 1..n, each once); other ranges must not overlap.
        std::map<std::pair<int, int>, std::vector<int>> groups;
        bool rangesOk = true;
        for (const auto& l : pad.layers)
        {
            if (l.loVel < 1 || l.hiVel > 127 || l.loVel > l.hiVel)
            {
                out.push_back ({ Sev::error, "bad-velocity", which + ": velocity " + std::to_string (l.loVel) + ".." + std::to_string (l.hiVel) + " is not within 1..127", i });
                rangesOk = false;
                continue;
            }
            groups[{ l.loVel, l.hiVel }].push_back (l.roundRobin);
        }
        for (auto a = groups.begin(); a != groups.end(); ++a)
        {
            std::vector<int> pos = a->second;
            std::sort (pos.begin(), pos.end());
            bool rr = true;
            if (pos.size() == 1) rr = pos[0] == 0 || pos[0] == 1;
            else for (std::size_t k = 0; k < pos.size(); ++k) rr = rr && pos[k] == (int) k + 1;
            if (! rr)
                out.push_back ({ Sev::error, "bad-round-robin", which + ": the " + std::to_string (pos.size()) + " layers at velocity "
                                                                + std::to_string (a->first.first) + ".." + std::to_string (a->first.second)
                                                                + " need round-robin positions 1.." + std::to_string (pos.size()) + ", each once", i });
            for (auto b = std::next (a); b != groups.end(); ++b)
                if (a->first.first <= b->first.second && b->first.first <= a->first.second)
                    out.push_back ({ Sev::error, "overlapping-layers", which + ": velocity " + std::to_string (a->first.first) + ".." + std::to_string (a->first.second)
                                                                     + " overlaps " + std::to_string (b->first.first) + ".." + std::to_string (b->first.second), i });
        }
        if (rangesOk)
        {
            std::vector<bool> covered (128, false);
            for (const auto& [range, pos] : groups) for (int v = range.first; v <= range.second; ++v) covered[(std::size_t) v] = true;
            if (std::find (covered.begin() + 1, covered.end(), false) != covered.end())
                out.push_back ({ Sev::warning, "velocity-gap", which + ": some velocities play nothing", i });
        }
    }
}


/** The kit's program from the items written (`outcomes`); a layer whose item was not written is left out
 *  and named in `notes`. */
Program kitProgram (const KitSpec& spec, const KitPlan& kp, const std::vector<ItemOutcome>& outcomes, std::vector<std::string>& notes)
{
    Program prog;
    prog.name = spec.name;
    for (std::size_t i = 0; i < spec.pads.size() && i < kp.uses.size(); ++i)
    {
        const auto& pad = spec.pads[i];
        std::map<std::pair<int, int>, int> groupSize;
        for (const auto& l : pad.layers) ++groupSize[{ l.loVel, l.hiVel }];
        for (std::size_t j = 0; j < pad.layers.size() && j < kp.uses[i].size(); ++j)
        {
            const auto idx = kp.uses[i][j];
            const auto& l = pad.layers[j];
            if (idx >= kp.plan.items.size() || idx >= outcomes.size() || outcomes[idx].state != ItemState::done)
            {
                notes.push_back ("pad " + std::to_string (i + 1) + ": item " + std::to_string (l.item.id) + " was not written; its layer is left out");
                continue;
            }
            const auto& p = kp.plan.items[idx];
            Zone z;
            z.sample = p.relativePath;   // the program is in the kit's root folder
            z.loKey = z.hiKey = z.rootKey = pad.note;
            z.loVel = l.loVel;
            z.hiVel = l.hiVel;
            const int n = groupSize[{ l.loVel, l.hiVel }];
            if (n > 1) { z.seqLength = n; z.seqPosition = l.roundRobin; }
            z.loop = LoopMode::oneShot;
            z.label = pad.label.empty() ? p.info.name : pad.label;
            prog.zones.push_back (std::move (z));
        }
    }
    return prog;
}

} // namespace

bool KitPlan::hasErrors() const
{
    return plan.hasErrors() || std::any_of (issues.begin(), issues.end(), [] (const KitIssue& i) { return i.severity == KitIssue::Severity::error; });
}

Result<KitPlan> planKit (const KitSpec& spec, const ItemCatalogue& catalogue, ExportSettings settings)
{
    KitPlan kp;
    validate (spec, kp.issues);
    std::vector<ItemRef> distinct;
    std::set<ItemRef> seen;
    for (const auto& pad : spec.pads)
        for (const auto& l : pad.layers)
            if (seen.insert (l.item).second) distinct.push_back (l.item);
    settings.pack.name = spec.name;
    const KitStore store (spec.name, distinct);
    auto plan = planExport (store, catalogue, KitStore::root, settings);
    if (! plan) return plan.error();
    kp.plan = std::move (*plan);
    std::map<ItemRef, std::size_t> indexOf;
    for (const auto& p : kp.plan.items) indexOf.emplace (p.info.ref, p.index);
    for (std::size_t i = 0; i < spec.pads.size(); ++i)
    {
        std::vector<std::size_t> row;
        for (const auto& l : spec.pads[i].layers)
        {
            const auto it = indexOf.find (l.item);
            const bool missing = it == indexOf.end() || kp.plan.items[it->second].skipped;
            if (missing)
                kp.issues.push_back ({ KitIssue::Severity::error, "missing-item",
                                       "pad " + std::to_string (i + 1) + ": item " + std::to_string (l.item.id) + " cannot be exported"
                                       + (it == indexOf.end() ? std::string() : " (" + kp.plan.items[it->second].skipReason + ")"), i });
            row.push_back (it == indexOf.end() ? kp.plan.items.size() : it->second);
        }
        kp.uses.push_back (std::move (row));
    }
    // A dry run of the program, as if every item were written: the format must be able to hold it.
    if (spec.format == ProgramFormat::mpcXpm)
    {
        kp.issues.push_back ({ KitIssue::Severity::warning, unverifiedIssueCode, xpmUnverifiedNote, std::nullopt });
        for (std::size_t i = 0; i < spec.pads.size(); ++i)
        {
            const auto& pad = spec.pads[i];
            const std::string which = "pad " + std::to_string (i + 1) + (pad.label.empty() ? "" : " (" + pad.label + ")");
            if (pad.layers.size() > xpmMaxLayers)
                kp.issues.push_back ({ KitIssue::Severity::error, "program-refused", which + ": " + std::to_string (pad.layers.size())
                                       + " layers; an MPC program is written with " + std::to_string (xpmMaxLayers) + " per pad at most (to verify)", i });
            if (std::any_of (pad.layers.begin(), pad.layers.end(), [] (const KitLayer& l) { return l.roundRobin > 1; }))
                kp.issues.push_back ({ KitIssue::Severity::error, "program-refused", which
                                       + ": a round robin cannot be written in an MPC program yet (the cycle mode is not known from public sources); use SFZ or Decent Sampler", i });
        }
    }
    Program dry;
    dry.name = spec.name;
    for (const auto& p : kp.plan.items)
    {
        if (p.skipped) continue;
        Zone z;
        z.sample = p.relativePath;
        dry.zones.push_back (std::move (z));
    }
    if (! dry.zones.empty())
    {
        std::vector<std::string> ignored;   // XPM notes on layers: the pad checks above report those as issues
        auto text = spec.format == ProgramFormat::sfz ? writeSfz (dry)
                  : spec.format == ProgramFormat::decentSampler ? writeDecentSampler (dry)
                  : writeMpcXpm (dry, XpmProgramType::drum, ignored);
        if (! text) kp.issues.push_back ({ KitIssue::Severity::error, "program-refused", text.error().message, std::nullopt });
    }
    return kp;
}

std::string kitProgramPath (const KitSpec& spec, const KitPlan& kp) { return programFileNameIn (kp.plan, "", spec.format); }

std::vector<ProgramFile> kitPrograms (const KitSpec& spec, const KitPlan& kp, const std::vector<ItemOutcome>& outcomes)
{
    const auto format = spec.format;
    ProgramFile f;
    f.kind = programFormatName (format);
    if (format == ProgramFormat::mpcXpm) f.notes.push_back (xpmUnverifiedNote);
    const auto prog = kitProgram (spec, kp, outcomes, f.notes);
    if (prog.zones.empty()) return {};
    auto text = format == ProgramFormat::sfz ? writeSfz (prog)
              : format == ProgramFormat::decentSampler ? writeDecentSampler (prog)
              : writeMpcXpm (prog, XpmProgramType::drum, f.notes);
    if (! text) return {};
    f.content = std::move (*text);
    f.zones = prog.zones.size();
    f.relativePath = kitProgramPath (spec, kp);
    return { std::move (f) };
}

} // namespace sv::exp
