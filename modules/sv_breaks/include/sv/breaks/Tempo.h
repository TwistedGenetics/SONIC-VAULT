#pragma once
// The tempo of a break (BREAK-WORKFLOW-SPEC.md, sections 2 and 4). 4/4 only. A tempo is an exact fraction and
// always says where it comes from. Nothing here listens to the sound: there is no detection.
#include "sv/breaks/Exact.h"
#include "sv/contracts/Collections.h"
#include "sv/core/Result.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::breaks {

namespace errc {
inline constexpr const char* badRegion = "break_region_invalid";
inline constexpr const char* badBars = "break_bars_invalid";
inline constexpr const char* badTempo = "break_tempo_invalid";
inline constexpr const char* noProjectTempo = "break_project_without_tempo";
} // namespace errc

inline constexpr int beatsPerBar = 4;
inline constexpr int minBars = 1, maxBars = 64;
inline constexpr int minBpm = 20, maxBpm = 999;                 // as time.source_bpm and target_bpm of a recipe
inline constexpr int minRate = 8000, maxRate = 192000;

/** The selected part of the source: [start, end) in the file's own frames, at the file's own rate. */
struct SourceRegion
{
    std::int64_t start = 0, end = 0;
    std::int64_t sourceFrames = 0;                              // the whole file
    int sampleRate = 0;
    std::int64_t length() const { return end - start; }
    bool operator== (const SourceRegion&) const = default;
};
/** Empty, outside the source, or an unusable rate: refused with the reason. */
Result<void> checkRegion (const SourceRegion&);

/** source: bars stated for the selected region. typed: a number a person typed. project: a song project's tempo. */
enum class TempoOrigin { source, typed, project };
const char* tempoOriginName (TempoOrigin);                       // "source", "typed", "project"

struct ProjectRef
{
    contracts::NodeId id;
    std::string uuid, name;
    bool operator== (const ProjectRef&) const = default;
};

struct Tempo
{
    Fraction bpm;                                               // exact
    TempoOrigin origin = TempoOrigin::typed;
    int bars = 0;                                               // origin source: the bars stated
    std::optional<ProjectRef> project;                          // origin project
};

/** 240 x bars x rate / frames. */
Result<Tempo> tempoFromBars (const SourceRegion&, int bars);
/** "170" or "174.25": digits, at most one point and four places after it. */
Result<Tempo> typedTempo (std::string_view text);
/** The tempo stored with a song project, to the nearest 1/10,000 BPM. */
Result<Tempo> projectTempo (const contracts::NodeInfo&);

/** The song projects that hold any of `items` (the original, its edited samples), at any depth; the nearest project
    counts. Smart folders are not opened: what is in them is a search, not a place. */
struct ProjectTempos
{
    std::vector<Tempo> tempos;                                  // one per project that has a tempo, in the tree's order
    std::vector<ProjectRef> withoutTempo;
    /** The tempo when every project found with one agrees; nullopt for none or different ones: then a person chooses. */
    std::optional<Tempo> only() const;
};
Result<ProjectTempos> projectTemposOf (const contracts::CollectionStore&, const std::vector<contracts::ItemRef>& items);

/** 60 x rate / bpm: source frames in one beat, exact. For origin source it is length / (4 x bars). */
std::optional<Fraction> framesPerBeat (const Tempo&, int sampleRate);
/** For showing: "136.00" (a half goes up). */
std::string bpmText (Fraction bpm, int places = 2);

} // namespace sv::breaks
