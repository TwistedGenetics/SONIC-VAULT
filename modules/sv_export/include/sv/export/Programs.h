#pragma once
// Program (instrument) files written beside exported samples (architecture §9): SFZ, Decent Sampler and
// MPC XPM. SFZ and Decent Sampler are written from the author's knowledge of their public documentation;
// every element used is listed in the profiles (schema/export-profiles/sfz.json, decent-sampler.json) as
// to-verify, and nothing is called compatible before the owner loads a file in a player.
//
// MPC XPM (D-51, 15 December 2026): written from public format knowledge only (docs/research/export/
// XPM-PUBLIC-FORMAT-NOTES.md lists every element and where it comes from). The owner's reference .xpm
// files have not arrived, so no element is verified against a file the MPC software wrote, and no MPC has
// loaded one. Every XPM output says so: in the file (a comment), in the program's notes (the manifest's
// programs[].notes and the job report), and as a plan warning (`hardware-compatibility-unverified`).
#include "sv/export/Exporter.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* sfzWriterVersion = "program-sfz/0.1";
inline constexpr const char* dspresetWriterVersion = "program-dspreset/0.1";
inline constexpr const char* xpmWriterVersion = "program-xpm/0.1";
/** The note every XPM output carries (file comment, program notes, plan warning). */
inline constexpr const char* xpmUnverifiedNote =
    "hardware compatibility unverified: MPC XPM written from public format knowledge (program-xpm/0.1); "
    "not compared with the owner's reference .xpm files and not loaded on an MPC";
/** The plan warning's code for outputs whose device or format compatibility is not verified. */
inline constexpr const char* unverifiedIssueCode = "hardware-compatibility-unverified";
/** The plan warning's code for a program or a format profile written from its documentation and not yet loaded
 *  in a player (SFZ, Decent Sampler). */
inline constexpr const char* formatUnverifiedIssueCode = "format-compatibility-unverified";
inline constexpr const char* sfzUnverifiedNote =
    "format compatibility unverified: SFZ written from the format's documentation as the author knows it (program-sfz/0.1); "
    "not checked against sfzformat.com and not loaded in a player";
inline constexpr const char* dspresetUnverifiedNote =
    "format compatibility unverified: Decent Sampler preset written from the format's documentation as the author knows it "
    "(program-dspreset/0.1); not loaded in Decent Sampler";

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

/** MPC program type: a drum program (one instrument per pad note, its layers by velocity) or a keygroup
 *  program (one instrument per key range). */
enum class XpmProgramType { drum, keygroup };
/** The most layers one XPM instrument is written with (public knowledge: four; to verify on the device). */
inline constexpr std::size_t xpmMaxLayers = 4;
/** MPC .xpm XML (program-xpm/0.1, hardware compatibility unverified). Drum: zones are grouped by root key
 *  (the pad's note); keygroup: by key range. Within an instrument, layers are ordered by velocity. What the
 *  format cannot hold as written here is left out and said in `notes`, never written wrongly: round-robin
 *  steps after the first (the MPC's cycle mode is not known from public sources), layers beyond
 *  xpmMaxLayers, loops (not written in 0.1). Refuses invalid zones as writeSfz does, a sample path with a
 *  folder (the MPC looks for samples beside the program; to verify), and a program with no zone. */
Result<std::string> writeMpcXpm (const Program&, XpmProgramType, std::vector<std::string>& notes);

enum class ProgramFormat { sfz, decentSampler, mpcXpm };
/** "sfz", "dspreset", "xpm": the file extension, the manifest's programs[].kind and the profile's
 *  program_formats value. */
const char* programFormatName (ProgramFormat);
std::optional<ProgramFormat> programFormatFromName (const std::string&);

/** Every program format this module writes. */
std::vector<ProgramFormat> allProgramFormats();
/** Whether a program format has been verified: on the device (MPC), or in a player (SFZ, Decent Sampler). None
 *  is: verification is an owner step, recorded here when it is done. */
bool programFormatVerified (ProgramFormat);
/** What every output of an unverified program format is labelled with (D-51, D-52): the plan warning's code and
 *  text (they reach the manifest's issues and the job report), and the short label the screens show. Empty text
 *  only for a verified format. */
const char* programUnverifiedIssueCode (ProgramFormat);
const char* programUnverifiedNote (ProgramFormat);
const char* programScreenLabel (ProgramFormat);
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
 *  robins), otherwise a drum kit on consecutive keys from `baseNote`. XPM: a multisample is a keygroup
 *  program, a drum kit a drum program; each XPM program's notes start with xpmUnverifiedNote. */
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
