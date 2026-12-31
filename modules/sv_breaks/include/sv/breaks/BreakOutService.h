#pragma once
// Break Out through the app's own export service (D-74): its catalogue, its render store, its job rows, its read-back.
// The slices are those of the open edit. They are not added to the library: the job records the original and each slice's
// recipe hash. Any thread; prepare() only reads. Library target sv_breaks_app.
#include "sv/breaks/BreakOut.h"
#include "sv/export/ExportService.h"
#include "sv/recipe/Recipe.h"

namespace sv::breaks {

struct BreakOutRequest
{
    std::int64_t sampleId = 0;                                  // the original
    std::string breakName;                                      // the slices are "<this> S01", "<this> S02", ...
    std::string folderName;                                     // as typed
    std::filesystem::path destination;                          // the folder that gets the new folder
    Tempo tempo;                                                // the break's own, never the target
    std::vector<recipe::Recipe> slices;                         // EditSession::sliceRecipes()
    int baseNote = defaultBaseNote;
};

struct PreparedBreakOut
{
    BreakOutPlan plan;
    exp::PreparedExport prepared;                               // blockers: why it cannot be written
    /** Every slice is a plain cut and is written with the source's own sample values: no dither, bit for bit. */
    bool exact = false;
    /** WAV files, SFZ, MIDI and manifest. */
    std::size_t files() const { return plan.notes.size() + 3; }
};

/** "<break> S01": the slice's name. A name so long that the file system would cut the number off is shortened before the number. */
std::string breakSliceName (const std::string& breakName, std::int64_t index);

/** Only the region differs from a recipe that changes nothing. */
bool isPlainCut (const recipe::Recipe&);

/** What the slices are written as. */
struct BreakOutSound
{
    int sampleRate = 0, bitDepth = 0, channels = 0;
    bool isFloat = false;
    bool plain = false;                                         // no slice is edited: "like the source"
    bool exact = false;                                         // plain, and the word length holds every sample value: no dither
};
/** Reads the library only. */
Result<BreakOutSound> breakOutSound (db::Database&, std::int64_t sampleId, const std::vector<recipe::Recipe>& slices);

/** Plans and checks; writes nothing. An existing folder is one of the blockers and cannot be confirmed away. */
Result<PreparedBreakOut> prepareBreakOut (const exp::ExportService&, const BreakOutRequest&);
/** The service's run: whole or not there, every source compared as it is read, every file read back, the job recorded. */
Result<exp::ExportOutcome> runBreakOut (exp::ExportService&, const PreparedBreakOut&, const contracts::CancelToken&, exp::ExportProgress&);

} // namespace sv::breaks
