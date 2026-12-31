#pragma once
// Grid slices through the commands that exist (BREAK-WORKFLOW-SPEC.md sections 1 and 3): the editor's undo history and
// the library's organisation undo. Nothing here writes a sound or changes a recipe. Library target sv_breaks_editor.
#include "sv/breaks/Grid.h"
#include "sv/editor/EditSession.h"
#include "sv/virtual/Slices.h"

#include <memory>

namespace sv::breaks {

/** The session's region, in the file's own frames and rate. */
SourceRegion regionOf (const editor::EditSession&);
/** The nearest zero crossing at or before a frame, at most maxBack frames away (tg.zero-crossing/1). */
SnapBack zeroCrossingsOf (std::shared_ptr<const render::SourcePcm> pcm, std::int64_t maxBack, dsp::Slope slope = dsp::Slope::any);

/** A marker of a person, or with a slice, keeps grid markers this far away, as the editor's own beat grid does. */
inline constexpr double keepApartMs = 30.0;

/** The grid's markers that a session gets: those far enough from the markers that stay. */
std::vector<std::int64_t> gridStarts (const editor::EditSession&, const GridSlices&);
/** One undo step "Beat Grid Slices": earlier detected markers go, a person's markers and those with slices stay.
    Refused when the slices were worked out for another region. */
editor::EditResult applyGridSlices (editor::EditSession&, const GridSlices&);
/** The same for virt::replaceDetectedMarkers (one organisation undo step), the region's start included. `existing`: the
    markers the library has now (virt::sliceMarkers). */
std::vector<virt::SliceMarker> libraryMarkers (const GridSlices&, const std::vector<virt::SliceMarker>& existing);

} // namespace sv::breaks
