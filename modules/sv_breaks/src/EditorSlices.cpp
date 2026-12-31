#include "sv/breaks/EditorSlices.h"
#include "sv/dsp/Onsets.h"
#include <algorithm>
#include <cmath>

namespace sv::breaks {

namespace {
/** Not nearer than keepApartMs to a kept marker; on the same frame counts as near (that marker does the work). */
bool isFree (std::int64_t frame, const std::vector<std::int64_t>& kept, int rate)
{
    const auto apart = std::max<std::int64_t> (1, std::llround (keepApartMs / 1000.0 * rate));
    return std::none_of (kept.begin(), kept.end(), [&] (std::int64_t k) { return (k > frame ? k - frame : frame - k) < apart; });
}
} // namespace

SourceRegion regionOf (const editor::EditSession& s)
{
    const auto& r = s.recipe();
    return { r.region.startFrame, r.region.endFrame, r.source.frames, (int) r.source.sampleRate };
}

SnapBack zeroCrossingsOf (std::shared_ptr<const render::SourcePcm> pcm, std::int64_t maxBack, dsp::Slope slope)
{
    if (! pcm || maxBack <= 0) return {};
    return [pcm, maxBack, slope] (std::int64_t frame)
    {
        std::vector<const float*> channels;
        for (const auto& c : pcm->channels) channels.push_back (c.data());
        return dsp::snapBackToZeroCrossing (dsp::PlanarView { channels.data(), (int) channels.size(), pcm->frames() }, frame, maxBack, slope);
    };
}

std::vector<std::int64_t> gridStarts (const editor::EditSession& session, const GridSlices& grid)
{
    std::vector<std::int64_t> kept, starts;
    for (const auto& m : session.sliceMarkers()) if (m.kept()) kept.push_back (m.frame);
    for (std::size_t i = 1; i < grid.slices.size(); ++i)        // the region's start is the first slice without a marker
        if (isFree (grid.slices[i].marker.value, kept, grid.region.sampleRate)) starts.push_back (grid.slices[i].marker.value);
    return starts;
}

editor::EditResult applyGridSlices (editor::EditSession& session, const GridSlices& grid)
{
    editor::EditResult refused;
    if (! (regionOf (session) == grid.region))
    {
        refused.errors.push_back ({ "", "the selected part has changed since the grid was worked out" });
        return refused;
    }
    return session.replaceSlices (gridStarts (session, grid), "Beat Grid Slices", editor::SliceDetection::beatGridId);
}

std::vector<virt::SliceMarker> libraryMarkers (const GridSlices& grid, const std::vector<virt::SliceMarker>& existing)
{
    std::vector<std::int64_t> kept;
    for (const auto& m : existing) if (m.detector == "user" || m.sliceVirtualId) kept.push_back (m.startFrame);
    std::vector<virt::SliceMarker> out;
    for (std::size_t i = 0; i < grid.slices.size(); ++i)
    {
        const auto frame = grid.slices[i].marker.value;
        if (i > 0 && ! isFree (frame, kept, grid.region.sampleRate)) continue;
        virt::SliceMarker m;
        m.startFrame = frame;
        m.detector = editor::SliceDetection::beatGridId;
        out.push_back (std::move (m));
    }
    return out;
}

} // namespace sv::breaks
