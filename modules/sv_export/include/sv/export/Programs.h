#pragma once
// Program (instrument) files written beside exported samples (architecture §9): SFZ and Decent Sampler.
// Both formats are written from the author's knowledge of their public documentation; every element used
// is listed in the profiles (schema/export-profiles/sfz.json, decent-sampler.json) as to-verify, and
// nothing is called compatible before the owner loads a file in a player. MPC XPM stays blocked until the
// owner supplies reference programs.
#include "sv/export/Exporter.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* sfzWriterVersion = "program-sfz/0.1";
inline constexpr const char* dspresetWriterVersion = "program-dspreset/0.1";

enum class LoopMode { none, oneShot, loopContinuous, loopSustain };

struct Zone
{
    std::string sample;                 // path relative to the program file, '/'-separated
    int loKey = 0, hiKey = 127, rootKey = 60;
    int loVel = 1, hiVel = 127;
    int seqLength = 1, seqPosition = 1; // round robin
    LoopMode loop = LoopMode::none;
    std::optional<std::int64_t> loopStart, loopEnd;   // frames; loopEnd is the last frame of the loop
    std::string label;
};

struct Program
{
    std::string name;
    std::vector<Zone> zones;
};

/** SFZ text. Refuses sample paths a parser could misread ('=', '<', '>', line breaks) and invalid ranges. */
Result<std::string> writeSfz (const Program&);
/** Decent Sampler .dspreset XML. */
Result<std::string> writeDecentSampler (const Program&);

enum class ProgramFormat { sfz, decentSampler };
enum class KitLayout { automatic, drumKit, multisample };

struct ProgramOptions
{
    ProgramFormat format = ProgramFormat::sfz;
    KitLayout layout = KitLayout::automatic;
    int baseNote = 36;          // drum kits: first key (MIDI number)
    bool oneShotDrums = true;   // SFZ loop_mode=one_shot for drum kits
};

using ProgramFile = ExtraFile;

/** One program per output folder holding written items. Automatic layout: a multisample when every item
 *  in the folder has a root note and there are at least two distinct roots (equal roots become round
 *  robins), otherwise a drum kit on consecutive keys from `baseNote`. */
std::vector<ProgramFile> buildPrograms (const ExportPlan&, const std::vector<ItemOutcome>&, const ProgramOptions&);
/** The paths buildPrograms can write for this plan, before anything is written: one per output folder that
 *  holds a planned item (a folder whose items all fail gets no program, so this is the most it writes).
 *  For ExportRequest::plannedExtraFiles, so the pre-flight counts them (path lengths, E-114). */
std::vector<std::string> programPaths (const ExportPlan&, const ProgramOptions&);
/** The file name a program in `folder` gets: the folder's own name (the root's: the pack's), suffixed only
 *  if it would collide with an item or the manifest written there. */
std::string programFileNameIn (const ExportPlan&, const std::string& folder, ProgramFormat);

/** Key ranges for sorted, distinct roots: each zone reaches halfway to its neighbours. */
std::vector<std::pair<int, int>> splitKeyRanges (const std::vector<int>& sortedDistinctRoots);

} // namespace sv::exp
