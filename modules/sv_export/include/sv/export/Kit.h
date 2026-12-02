#pragma once
// Kit builder (F-20; architecture §9.1): a drum kit as data, planned through the ordinary planner (names,
// collisions, formats, conversions, path limits) and written with an SFZ or Decent Sampler program beside
// its samples. Engine and data model only; no GUI (no export GUI design is approved). Device kit formats
// (MPC XPM, Polyend PTI, M8 instruments) are not written: they wait for reference files and decisions.
//
// A kit is pads; a pad plays on one MIDI note and holds layers; a layer is one catalogue item over a
// velocity range, optionally one step of a round robin. Every item is exported once, however many layers
// use it. Everything the kit cannot do exactly is a KitIssue error, never a silent change.
#include "sv/export/Planner.h"
#include "sv/export/Programs.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* kitModelVersion = "kit/0.1";

struct KitLayer
{
    ItemRef item;
    int loVel = 1, hiVel = 127;
    int roundRobin = 0;          // 0: none; otherwise this layer's position (1..n) among the layers sharing its velocity range
};

struct KitPad
{
    std::string label;           // shown in the program; empty: the first layer's item name
    int note = 36;               // MIDI note 0..127; also the root key, so the sample plays unpitched
    std::vector<KitLayer> layers;
};

struct KitSpec
{
    std::string name;            // the kit's folder and program name
    std::vector<KitPad> pads;
    std::size_t maxPads = 0;           // a device's limit (a profile fact); 0: none
    std::size_t maxLayersPerPad = 0;   // 0: none
    ProgramFormat format = ProgramFormat::sfz;
};

struct KitIssue
{
    enum class Severity { warning, error };
    Severity severity = Severity::error;
    std::string code;            // empty-kit, too-many-pads, empty-pad, note-out-of-range, duplicate-note, too-many-layers,
                                 // bad-velocity, overlapping-layers, bad-round-robin, missing-item, program-refused
    std::string detail;
    std::optional<std::size_t> pad;
};

struct KitPlan
{
    std::string version = kitModelVersion;
    ExportPlan plan;             // the kit's folder: every distinct item once
    std::vector<KitIssue> issues;
    /** Where each layer's item is in plan.items: uses[pad][layer]. */
    std::vector<std::vector<std::size_t>> uses;
    bool hasErrors() const;
};

/** Plans the kit. `settings.pack.name` is replaced by the kit's name; the rest (rules, template, audio
 *  target, manifest) is the caller's, as for any export. Errors in the kit's own structure are issues; a
 *  failure to plan (an unreadable catalogue) is the planner's error. The program is also written once
 *  here, as if every item were written, so a sample path the format cannot hold is a `program-refused`
 *  issue before the export, not a missing program after it. */
Result<KitPlan> planKit (const KitSpec&, const ItemCatalogue&, ExportSettings settings);

/** The relative path of the kit's program in the export (for ExportRequest::plannedExtraFiles). */
std::string kitProgramPath (const KitSpec&, const KitPlan&);

/** The kit's program from the items actually written: zones of an item that failed are left out and named
 *  in the program's notes. For ExportRequest::extraFiles. Empty if no layer was written. */
std::vector<ProgramFile> kitPrograms (const KitSpec&, const KitPlan&, const std::vector<ItemOutcome>&);

} // namespace sv::exp
