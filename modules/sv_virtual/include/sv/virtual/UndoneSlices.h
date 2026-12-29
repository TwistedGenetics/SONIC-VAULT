#pragma once
// SV-ENG-047 (Review 08, section 6): slices that Undo took back in this session and that only Redo can bring back. Redo does not outlive the
// app, so Quit asks about them. Read from the undone steps in the journal, not from what an editor shows: no other edit can be taken for an Undo,
// and it does not matter whether an editor is open.
#include "sv/virtual/Slices.h"
#include "sv/virtual/UndoSession.h"

namespace sv::virt {

struct UndoneSlices
{
    std::int64_t virtualId = 0;
    std::string name;
    std::size_t missing = 0;                 // markers of the newest undone state that the library does not have now
    std::vector<SliceMarker> markers;        // that state
    bool sampleThere = false;                // the edited sample is in the library, and not in Recently deleted
    bool plainRedo = false;                  // Redo alone brings it back: no unrelated undone step lies in the way
};

/** Every edited sample with such slices; empty when there are none. */
Result<std::vector<UndoneSlices>> undoneSlices (const UndoSession&, const Organiser&);

/** Brings all of them back, or changes nothing. By Redo where only steps of these samples lie on the way; otherwise the markers alone, as a new
    step, so that unrelated undone changes stay undone. Refused (conflict) when the slices in the library are not the ones the undone step left. */
Result<void> restoreUndoneSlices (UndoSession&, Organiser&, const WriteGuard&);

/** The same for one sample, by Redo only (closing an editor while the app goes on). */
Result<void> redoUndoneSlices (UndoSession&, Organiser&, std::int64_t virtualId);

} // namespace sv::virt
