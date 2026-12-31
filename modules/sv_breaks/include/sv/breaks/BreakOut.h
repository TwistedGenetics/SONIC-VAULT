#pragma once
// Break Out (BREAK-WORKFLOW-SPEC.md section 5): the slices of a break as WAV files, an SFZ kit and a MIDI file with the
// break's own timing, in one new folder. Uses the kit planner and the export transaction (sv_export): complete or not
// there, and never into a folder that exists. Library target sv_breaks_out.
#include "sv/breaks/Grid.h"
#include "sv/breaks/MidiFile.h"
#include "sv/export/Exporter.h"
#include "sv/export/Kit.h"
#include "sv/export/Rendering.h"
#include "sv/export/Verify.h"

#include <string>
#include <vector>

namespace sv::breaks {

namespace errc {
inline constexpr const char* tooManySlices = "break_too_many_slices";
inline constexpr const char* slicesTooClose = "break_slices_too_close";
inline constexpr const char* sliceNotAsSource = "break_slice_not_as_source";    // stretched, repitched, reversed, or another part
inline constexpr const char* badBreakOut = "break_out_invalid";
} // namespace errc

inline constexpr const char* breakOutVersion = "break-out/1";
inline constexpr const char* midiFileKind = exp::midiProgramKind;              // the manifest's programs[].kind
inline constexpr int defaultBaseNote = 36;                      // C1 where note 60 is C3 (Live's naming)

struct BreakSlice
{
    contracts::ItemRef item;                                    // the slice (an edited sample), or a file that is just that slice
    SourceFrame start;
};

struct BreakOutSpec
{
    std::string name;                                           // the folder's name
    SourceRegion region;
    Tempo tempo;                                                // the break's own
    std::vector<BreakSlice> slices;                             // from the region's start, each up to the next, the last to the end
    int baseNote = defaultBaseNote;                             // slice 1; every next slice one key higher
    exp::ExportSettings settings;                               // name rules, file template, word length
};

/** One line of the mapping: what a person or a program needs to rebuild the break. */
struct SliceNote
{
    int note = 0;
    std::int64_t tick = 0, offTick = 0;
    SourceFrame start, end;
    std::string file;                                           // in the folder
};

struct BreakOutPlan
{
    exp::KitSpec kit;
    exp::KitPlan kitPlan;
    std::vector<SliceNote> notes;
    std::string midi;                                           // the file's bytes
    std::int64_t microsecondsPerBeat = 0;
    std::string sfzPath, midiPath;                              // in the folder
    std::vector<std::string> mapping;                           // the MIDI entry's notes in the manifest
};

/** Plans it all, or says why not; writes nothing. `recipes` gives an edited sample's recipe. */
Result<BreakOutPlan> planBreakOut (const BreakOutSpec&, const exp::ItemCatalogue&, const exp::RecipeLookup& recipes);

/** Writes the plan: folder, slices, SFZ, MIDI, manifest. `request` gives the destination, library folders, job id and Cancel;
    its programs are set here. A replace confirmation in it is ignored: a folder that exists is refused (destination_exists). One slice that cannot be written ends the job and nothing stays. */
exp::ExportReport runBreakOut (const BreakOutPlan&, exp::ExportRequest request, exp::ExportFs&, exp::ItemSource&);

/** round (offset x 960 / frames per beat), a half up. */
std::optional<std::int64_t> tickOf (std::int64_t offsetFrames, Fraction framesPerBeat);
/** The nearest frame of a tick (a half up): the way back. */
std::optional<std::int64_t> frameOfTick (std::int64_t tick, Fraction framesPerBeat);

} // namespace sv::breaks
