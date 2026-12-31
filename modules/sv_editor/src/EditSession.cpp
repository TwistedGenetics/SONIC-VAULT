#include "sv/editor/EditSession.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace sv::editor {

using namespace sv::recipe;

EditSession::EditSession (Recipe initial, std::shared_ptr<const render::SourcePcm> p) : current (std::move (initial)), pcm (std::move (p))
{
    savedHash = recipe::recipeHash (current);
    if (pcm)
    {
        if (pcm->sampleRate != current.source.sampleRate || (std::int64_t) pcm->channels.size() != current.source.channels
            || pcm->frames() != current.source.frames)
            throw std::invalid_argument ("EditSession: the PCM does not match the recipe's source");
        for (const auto& c : pcm->channels) channelPtrs.push_back (c.data());
    }
}

bool EditSession::isModified() const { return recipe::recipeHash (current) != savedHash; }
void EditSession::markSaved() { savedHash = recipe::recipeHash (current); }

void EditSession::pushUndo (Entry e)
{
    undoStack.push_back (std::move (e));
    if (undoStack.size() > maxUndoSteps) undoStack.erase (undoStack.begin());
}

EditResult EditSession::commit (Recipe next, const std::string& label, EditResult result, bool fit)
{
    if (! result.errors.empty()) return result;
    if (fit) fitToEdit (next, result);
    result.errors = validate (next);
    if (! result.errors.empty()) return result;
    if (canonicalJson (next) == canonicalJson (current)) return result;   // nothing changed: no new state
    if (! gesture)
    {
        pushUndo ({ label, current, markers });
        redoStack.clear();
    }
    current = std::move (next);
    result.changed = true;
    return result;
}

void EditSession::setMarkers (std::vector<SliceMarker> next)
{
    markers = std::move (next);
    slicePoints.clear();
    for (const auto& m : markers) slicePoints.push_back (m.frame);
}

EditResult EditSession::commitSlices (std::vector<SliceMarker> next, const std::string& label, EditResult result)
{
    if (! result.errors.empty()) return result;
    // sorted by frame; at one frame the kept marker wins (rule 4)
    std::stable_sort (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b)
    {
        return a.frame != b.frame ? a.frame < b.frame : (a.kept() && ! b.kept());
    });
    next.erase (std::unique (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.frame == b.frame; }), next.end());
    for (const auto& m : next)
        if (m.frame <= current.region.startFrame || m.frame >= current.region.endFrame)
        {
            result.errors.push_back ({ "", "a slice must lie inside the region (" + std::to_string (m.frame) + ")" });
            return result;
        }
    if (next == markers) return result;
    if (! gesture)
    {
        pushUndo ({ label, current, markers });
        redoStack.clear();
    }
    setMarkers (std::move (next));
    result.changed = true;
    return result;
}

std::int64_t EditSession::snappedBack (std::int64_t frame, std::int64_t snapBack, dsp::Slope slope, EditResult& result) const
{
    if (snapBack <= 0 || ! pcm) return frame;
    const dsp::PlanarView v { channelPtrs.data(), (int) channelPtrs.size(), pcm->frames() };
    const auto s = dsp::snapBackToZeroCrossing (v, frame, snapBack, slope);
    if (s != frame) result.snappedTo = s;
    return s;
}

std::vector<SliceMarker> EditSession::plannedSlices (const SliceDetection& d, EditResult& why) const
{
    using M = SliceDetection::Method;
    const std::int64_t start = current.region.startFrame, end = current.region.endFrame, len = end - start;
    const double rate = (double) current.source.sampleRate;
    std::vector<SliceMarker> found;
    auto place = [&] (std::int64_t frame, const std::string& detector)
    {
        SliceMarker m;
        m.frame = frame;
        if (d.snapBack > 0 && pcm)
        {
            const dsp::PlanarView v { channelPtrs.data(), (int) channelPtrs.size(), pcm->frames() };
            m.frame = dsp::snapBackToZeroCrossing (v, frame, d.snapBack, d.slope);
        }
        m.detector = detector;
        return m;
    };
    double keepApartMs = d.keepApartMs;
    if (d.method == M::onsets)
    {
        if (! pcm) { why.errors.push_back ({ "", "the audio is not loaded" }); return {}; }
        const dsp::PlanarView v { channelPtrs.data(), (int) channelPtrs.size(), pcm->frames() };
        for (const auto& o : dsp::detectOnsets (v, pcm->sampleRate, d.onsets))
        {
            if (onsetInFirstSlice (o.frame, start, rate, d.onsets.minGapMs)) continue;
            auto m = place (o.frame, dsp::onsetMethodVersion);
            m.sensitivity = std::clamp (d.onsets.sensitivity, 0.0, 1.0);
            m.strength = std::clamp (o.strength, 0.0, 1.0);
            found.push_back (std::move (m));
        }
        keepApartMs = d.onsets.minGapMs;
    }
    else if (d.method == M::beatGrid)
    {
        if (! (d.bpm > 0) || ! std::isfinite (d.bpm)) { why.errors.push_back ({ "", "the beat grid needs the sample's tempo, and it has none" }); return {}; }
        if (d.perBeat < 1 || d.perBeat > 16) { why.errors.push_back ({ "", "slices per beat must be 1 to 16" }); return {}; }
        // marker k at the nearest frame to k x 60 x rate / (bpm x perBeat) from the region start: computed
        // from k each time, so a long grid does not drift
        const double num = 60.0 * rate, den = d.bpm * d.perBeat;
        if (num / den < 1.0) { why.errors.push_back ({ "", "the beat grid is finer than one frame" }); return {}; }
        for (std::int64_t k = 1;; ++k)
        {
            const auto f = start + (std::int64_t) std::llround ((double) k * num / den);
            if (f >= end) break;
            found.push_back (place (f, SliceDetection::beatGridId));
        }
    }
    else
    {
        if (d.count < 1 || d.count > len) { why.errors.push_back ({ "", "equal slicing needs 1 to " + std::to_string (len) + " slices" }); return {}; }
        // marker k at start + k x len / count, rounded to the nearest frame (exact integer arithmetic)
        for (std::int64_t k = 1; k < d.count; ++k)
            found.push_back (place (start + (2 * k * len + d.count) / (2 * (std::int64_t) d.count), SliceDetection::equalId));
    }
    // rule 4: the markers the user placed and those with slices stay; the earlier detections go
    std::vector<SliceMarker> next;
    for (const auto& m : markers) if (m.kept()) next.push_back (m);
    const auto apart = (std::int64_t) std::llround (keepApartMs / 1000.0 * rate);
    const auto keptCount = next.size();
    for (auto& m : found)
    {
        if (m.frame <= start || m.frame >= end) continue;
        bool nearKept = false;
        for (std::size_t i = 0; i < keptCount && ! nearKept; ++i) nearKept = std::llabs (next[i].frame - m.frame) < std::max<std::int64_t> (apart, 1);
        if (! nearKept) next.push_back (std::move (m));
    }
    std::sort (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.frame < b.frame; });
    next.erase (std::unique (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.frame == b.frame; }), next.end());
    const auto kept = std::count_if (next.begin(), next.end(), [] (const SliceMarker& m) { return m.kept(); });
    why.notes.push_back (std::to_string (next.size() + 1) + " slices ("
                         + std::string (d.method == M::onsets ? dsp::onsetMethodVersion : d.method == M::beatGrid ? SliceDetection::beatGridId : SliceDetection::equalId)
                         + (kept > 0 ? "; " + std::to_string (kept) + " marker(s) of yours or with slices kept" : std::string()) + ")");
    return next;
}

EditResult EditSession::applySlices (const SliceDetection& d, const std::string& label)
{
    EditResult res;
    auto next = plannedSlices (d, res);
    if (! res.ok()) return res;
    return commitSlices (std::move (next), label, std::move (res));
}

EditResult EditSession::detectSlices (const dsp::OnsetParams& params, std::int64_t snapBack, dsp::Slope slope)
{
    SliceDetection d;
    d.onsets = params;
    d.snapBack = snapBack;
    d.slope = slope;
    return applySlices (d);
}

EditResult EditSession::sliceBeatGrid (double bpm, int perBeat, std::int64_t snapBack, dsp::Slope slope)
{
    SliceDetection d;
    d.method = SliceDetection::Method::beatGrid;
    d.bpm = bpm;
    d.perBeat = perBeat;
    d.snapBack = snapBack;
    d.slope = slope;
    return applySlices (d, "Beat Grid Slices");
}

EditResult EditSession::sliceEqual (int count, std::int64_t snapBack, dsp::Slope slope)
{
    SliceDetection d;
    d.method = SliceDetection::Method::equal;
    d.count = count;
    d.snapBack = snapBack;
    d.slope = slope;
    return applySlices (d, "Equal Slices");
}

EditResult EditSession::addSlice (std::int64_t frame, std::int64_t snapBack)
{
    EditResult res;
    auto next = markers;
    SliceMarker m;
    m.frame = snappedBack (frame, snapBack, dsp::Slope::any, res);
    if (std::any_of (markers.begin(), markers.end(), [&] (const SliceMarker& x) { return x.frame == m.frame; })) return res;   // one there already
    next.push_back (std::move (m));
    return commitSlices (std::move (next), "Add Slice", std::move (res));
}

EditResult EditSession::moveSlice (std::size_t index, std::int64_t frame, std::int64_t snapBack)
{
    EditResult res;
    if (index >= markers.size()) { res.errors.push_back ({ "", "no such slice" }); return res; }
    auto next = markers;
    auto& m = next[index];
    const auto to = snappedBack (frame, snapBack, dsp::Slope::any, res);
    if (to == m.frame) return res;
    if (std::any_of (markers.begin(), markers.end(), [&] (const SliceMarker& x) { return x.frame == to; }))
    {
        res.errors.push_back ({ "", "another slice starts at " + std::to_string (to) });
        return res;
    }
    m.frame = to;
    m.detector = "user";             // moved by the user: detection keeps it there (rule 4)
    m.sensitivity.reset();
    m.strength.reset();
    return commitSlices (std::move (next), "Move Slice", std::move (res));
}

EditResult EditSession::removeSlice (std::size_t index)
{
    EditResult res;
    if (index >= markers.size()) { res.errors.push_back ({ "", "no such slice" }); return res; }
    if (markers[index].sliceId)
    {
        res.errors.push_back ({ "", "this marker has a slice (virtual sample " + std::to_string (*markers[index].sliceId)
                                        + "): removing it would leave that slice without its marker" });
        return res;
    }
    auto next = markers;
    next.erase (next.begin() + (std::ptrdiff_t) index);
    return commitSlices (std::move (next), "Remove Slice", std::move (res));
}

EditResult EditSession::clearSlices()
{
    std::vector<SliceMarker> next;
    for (const auto& m : markers) if (m.sliceId) next.push_back (m);
    EditResult res;
    if (! next.empty()) res.notes.push_back (std::to_string (next.size()) + " marker(s) with slices kept");
    return commitSlices (std::move (next), "Clear Slices", std::move (res));
}

EditResult EditSession::replaceSlices (std::vector<std::int64_t> starts, const std::string& label, const std::string& detector)
{
    std::vector<SliceMarker> next;
    for (const auto& m : markers) if (m.kept() && detector != "user") next.push_back (m);
    for (const auto& m : markers) if (m.sliceId && detector == "user") next.push_back (m);
    for (auto f : starts)
    {
        if (std::any_of (next.begin(), next.end(), [&] (const SliceMarker& x) { return x.frame == f; })) continue;
        SliceMarker m;
        m.frame = f;
        m.detector = detector;
        next.push_back (std::move (m));
    }
    return commitSlices (std::move (next), label);
}

EditResult EditSession::loadSliceMarkers (std::vector<SliceMarker> saved)
{
    EditResult res;
    for (std::size_t i = 0; i < saved.size(); ++i)
    {
        const auto f = saved[i].frame;
        if (f <= current.region.startFrame || f >= current.region.endFrame || (i > 0 && f <= saved[i - 1].frame))
        {
            res.errors.push_back ({ "", "saved slice marker " + std::to_string (i) + " (" + std::to_string (f) + ") is not inside the region in order" });
            return res;
        }
    }
    setMarkers (std::move (saved));
    savedMarkers = markers;
    return res;
}

std::vector<std::optional<std::int64_t>> EditSession::sliceIds() const
{
    std::vector<std::optional<std::int64_t>> ids { startSlice };
    for (const auto& m : markers)
        if (m.frame > current.region.startFrame && m.frame < current.region.endFrame) ids.push_back (m.sliceId);
    return ids;
}

void EditSession::setSliceIds (const std::vector<std::optional<std::int64_t>>& ids)
{
    if (ids.empty()) return;
    startSlice = ids[0];
    for (std::size_t i = 0; i + 1 < ids.size() && i < markers.size(); ++i) markers[i].sliceId = ids[i + 1];
    // the saved state follows the links (they are the library's, not an edit)
    for (auto& m : savedMarkers)
        for (const auto& c : markers)
            if (c.frame == m.frame) m.sliceId = c.sliceId;
}

bool EditSession::slicesModified() const
{
    if (markers.size() != savedMarkers.size()) return true;
    for (std::size_t i = 0; i < markers.size(); ++i)
    {
        const auto& a = markers[i];
        const auto& b = savedMarkers[i];
        if (a.frame != b.frame || a.detector != b.detector || a.sensitivity != b.sensitivity || a.strength != b.strength) return true;
    }
    return false;
}

void EditSession::markSlicesSaved() { savedMarkers = markers; }

std::vector<Recipe> EditSession::sliceRecipes() const
{
    std::vector<std::int64_t> starts { current.region.startFrame };
    for (auto p : slicePoints)
        if (p > current.region.startFrame && p < current.region.endFrame) starts.push_back (p);
    std::vector<Recipe> out;
    for (std::size_t i = 0; i < starts.size(); ++i)
    {
        Recipe r = current;
        r.region.startFrame = starts[i];
        r.region.endFrame = i + 1 < starts.size() ? starts[i + 1] : current.region.endFrame;
        r.loop = Loop {};
        if (r.time.mode == TimeMode::fitFrames)      // that length is the whole region's
        {
            r.time.mode = TimeMode::ratio;
            r.time.ratio = render::timeRatio (current);
            r.time.targetFrames.reset();
        }
        recipe::clearSlices (r);                     // one slice alone has no tempo to be fitted to: its own sound, whole, as a 1.0 recipe (ADR-0041)
        EditResult ignored;
        fitFades (r, ignored);
        out.push_back (std::move (r));
    }
    return out;
}

bool EditSession::undo()
{
    if (gesture) endGesture();
    if (undoStack.empty()) return false;
    Entry e = std::move (undoStack.back());
    undoStack.pop_back();
    redoStack.push_back ({ e.label, current, markers });
    current = std::move (e.recipe);
    setMarkers (std::move (e.slices));
    return true;
}

bool EditSession::redo()
{
    if (gesture) endGesture();
    if (redoStack.empty()) return false;
    Entry e = std::move (redoStack.back());
    redoStack.pop_back();
    undoStack.push_back ({ e.label, current, markers });
    current = std::move (e.recipe);
    setMarkers (std::move (e.slices));
    return true;
}

std::shared_ptr<const EditSession::RedoSteps> EditSession::redoSteps() const
{
    if (redoStack.empty()) return nullptr;
    return std::make_shared<const RedoSteps> (RedoSteps { redoStack });
}

void EditSession::restoreRedo (const std::shared_ptr<const RedoSteps>& steps)
{
    redoStack = steps != nullptr ? steps->steps : std::vector<Entry>();
}

void EditSession::beginGesture (std::string label)
{
    if (gesture) endGesture();
    gesture = Entry { std::move (label), current, markers };
}

void EditSession::endGesture()
{
    if (! gesture) return;
    Entry before = std::move (*gesture);
    gesture.reset();
    if (canonicalJson (before.recipe) == canonicalJson (current) && before.slices == markers) return;   // a drag that ended where it began
    pushUndo (std::move (before));
    redoStack.clear();
}

void EditSession::cancelGesture()
{
    if (! gesture) return;
    current = std::move (gesture->recipe);
    setMarkers (std::move (gesture->slices));
    gesture.reset();
}

void EditSession::setSelection (std::int64_t a, std::int64_t b)
{
    if (a > b) std::swap (a, b);
    const std::int64_t n = current.source.frames;
    sel = { std::clamp<std::int64_t> (a, 0, n), std::clamp<std::int64_t> (b, 0, n) };
}

void EditSession::selectAll() { sel = { 0, current.source.frames }; }

std::optional<std::int64_t> EditSession::nearestZeroCrossing (std::int64_t frame, Snap snap) const
{
    if (! pcm || snap.maxDistance <= 0) return std::nullopt;
    const dsp::PlanarView v { channelPtrs.data(), (int) channelPtrs.size(), pcm->frames() };
    return dsp::nearestZeroCrossing (v, frame, snap.maxDistance, snap.slope);
}

std::int64_t EditSession::snapped (std::int64_t frame, Snap snap, EditResult& result) const
{
    if (snap.maxDistance <= 0) return frame;
    if (! pcm) { result.notes.push_back ("no audio loaded: position not snapped"); return frame; }
    if (const auto z = nearestZeroCrossing (frame, snap))
    {
        result.snappedTo = *z;
        return *z;
    }
    result.notes.push_back ("no zero crossing within " + std::to_string (snap.maxDistance) + " frames: position not snapped");
    return frame;
}

// Fades are in output frames: when the region shrinks below a fade, the fade is shortened in the same
// edit (one undo step), so the recipe stays renderable. The bound is the output's length (the renderer's
// fade_too_long rule), which is the region's unless the pitch changes it (PB: until 14 December the
// region's length in source frames was used, refusing a valid fade on a sample pitched down).
void EditSession::fitToEdit (Recipe& next, EditResult& result) const
{
    // Only what this edit makes too long: a stored recipe that has the fault already is not changed by an edit of something else.
    if (next.region.endFrame <= next.region.startFrame) return;   // refused by commit's own check
    if (render::outputFrames (next) < render::outputFrames (current)) fitFades (next, result);
    const auto wanted = next.loop.crossfadeFrames.value_or (0);
    if (next.loop.enabled && wanted > 0 && next.loop.mode.value_or (LoopMode::forward) == LoopMode::forward && current.loop.enabled
        && current.loop.crossfadeFrames == next.loop.crossfadeFrames && fittingCrossfade (current, wanted) == wanted)
        if (const auto fits = fittingCrossfade (next, wanted); fits < wanted)
        {
            next.loop.crossfadeFrames = fits;
            result.notes.push_back (fits > 0 ? "loop crossfade shortened to fit" : "loop crossfade removed: there is no room for it");
        }
}

std::int64_t EditSession::fittingCrossfade (Recipe r, std::int64_t wanted)
{
    const auto& loop = r.loop;
    if (! loop.startFrame || ! loop.endFrame || *loop.startFrame < r.region.startFrame || *loop.endFrame > r.region.endFrame || *loop.endFrame <= *loop.startFrame)
        return wanted;                                            // not a loop of this region: the recipe's own check says so
    if (! r.loop.crossfadeCurve) r.loop.crossfadeCurve = Curve::linear;
    // the recipe's rule in source frames, then the renderer's in output frames (they differ by a frame's rounding when repitched)
    auto xf = std::min ({ wanted, *loop.startFrame - r.region.startFrame, (*loop.endFrame - *loop.startFrame) / 2 });
    for (; xf > 0; --xf)
    {
        r.loop.crossfadeFrames = xf;
        const auto why = render::checkRenderable (r);
        if (std::none_of (why.begin(), why.end(), [] (const Error& e) { return e.code == "loop_crossfade_no_room"; })) break;
    }
    return std::max<std::int64_t> (xf, 0);
}

void EditSession::fitFades (Recipe& r, EditResult& result) const
{
    if (r.region.endFrame - r.region.startFrame <= 0) return;
    const std::int64_t n = render::outputFrames (r);
    if (n <= 0) return;
    if (r.envelope.fadeIn.frames > n) { r.envelope.fadeIn.frames = n; result.notes.push_back ("fade-in shortened to fit the region"); }
    if (r.envelope.fadeOut.frames > n) { r.envelope.fadeOut.frames = n; result.notes.push_back ("fade-out shortened to fit the region"); }
}

// A recipe that fits a break by slices holds its points, and the first one is the start of the region: another crop needs its own (ADR-0041). Its cuts inside the crop stay
// where they are, whatever became of the markers since. Where the crop grows, the markers there give the cuts. A start that is no marker is only the edge of a crop.
void EditSession::followCrop (Recipe& next) const
{
    if (! next.time.slicePoints || next.region.endFrame <= next.region.startFrame) return;
    const auto& from = gesture && gesture->recipe.time.slicePoints ? gesture->recipe : current;      // of before the drag: its cuts come back when the crop does
    if (! from.time.slicePoints) return;
    std::vector<std::int64_t> points;
    for (const auto p : *from.time.slicePoints) if (p != from.region.startFrame) points.push_back (p);
    for (const auto m : slicePoints) if (m <= from.region.startFrame || m >= from.region.endFrame) points.push_back (m);
    std::sort (points.begin(), points.end());
    points.erase (std::unique (points.begin(), points.end()), points.end());
    next.time.slicePoints = slicePointsOf (next.region, points);
}

EditResult EditSession::setStartMarker (std::int64_t frame, Snap snap)
{
    EditResult res;
    Recipe next = current;
    next.region.startFrame = snapped (frame, snap, res);
    followCrop (next);
    fitFades (next, res);
    return commit (std::move (next), "Set Start", std::move (res));
}

EditResult EditSession::setEndMarker (std::int64_t frame, Snap snap)
{
    EditResult res;
    Recipe next = current;
    next.region.endFrame = snapped (frame, snap, res);
    followCrop (next);
    fitFades (next, res);
    return commit (std::move (next), "Set End", std::move (res));
}

EditResult EditSession::cropToSelection (Snap snap)
{
    EditResult res;
    if (sel.empty()) { res.errors.push_back ({ "", "select the part to keep first" }); return res; }
    Recipe next = current;
    next.region.startFrame = snapped (sel.start, snap, res);
    const auto startSnap = res.snappedTo;
    next.region.endFrame = snapped (sel.end, snap, res);
    if (! res.snappedTo) res.snappedTo = startSnap;
    followCrop (next);
    fitFades (next, res);
    return commit (std::move (next), "Crop", std::move (res));
}

EditResult EditSession::resetRegion()
{
    EditResult res;
    Recipe next = current;
    next.region.startFrame = 0;
    next.region.endFrame = current.source.frames;
    followCrop (next);
    return commit (std::move (next), "Reset Region", std::move (res));
}

EditResult EditSession::trimSilence (double thresholdDb, Snap snap)
{
    EditResult res;
    if (! pcm) { res.errors.push_back ({ "", "the audio is not loaded" }); return res; }
    const double floor = dsp::det::dbToGain (thresholdDb);
    const std::int64_t n = pcm->frames();
    auto loud = [&] (std::int64_t i)
    {
        for (const auto& c : pcm->channels) if (std::abs ((double) c[(std::size_t) i]) > floor) return true;
        return false;
    };
    std::int64_t a = 0, b = n;
    while (a < n && ! loud (a)) ++a;
    if (a == n) { res.errors.push_back ({ "", "everything is at or below the threshold" }); return res; }
    while (b > a && ! loud (b - 1)) --b;
    Recipe next = current;
    next.region.startFrame = snapped (a, snap, res);
    next.region.endFrame = snapped (b, snap, res);
    followCrop (next);
    fitFades (next, res);
    return commit (std::move (next), "Trim Silence", std::move (res));
}

EditResult EditSession::setReverse (bool reverse)
{
    Recipe next = current;
    next.region.reverse = reverse;
    return commit (std::move (next), reverse ? "Reverse" : "Un-reverse");
}

EditResult EditSession::setLoop (std::int64_t start, std::int64_t end, LoopMode mode, Snap snap)
{
    EditResult res;
    Recipe next = current;
    next.loop.enabled = true;
    next.loop.startFrame = snapped (start, snap, res);
    next.loop.endFrame = snapped (end, snap, res);
    next.loop.mode = mode;
    if (! next.loop.crossfadeFrames) next.loop.crossfadeFrames = 0;
    if (! next.loop.crossfadeCurve) next.loop.crossfadeCurve = Curve::linear;
    return commit (std::move (next), "Set Loop", std::move (res));
}

EditResult EditSession::loopSelection (Snap snap)
{
    if (sel.empty()) { EditResult r; r.errors.push_back ({ "", "select the loop first" }); return r; }
    return setLoop (sel.start, sel.end, current.loop.mode.value_or (LoopMode::forward), snap);
}

EditResult EditSession::clearLoop()
{
    Recipe next = current;
    next.loop = Loop {};
    next.loop.enabled = false;
    return commit (std::move (next), "Clear Loop");
}

EditResult EditSession::setFadeIn (std::int64_t frames, Curve curve, std::optional<double> shape)
{
    Recipe next = current;
    next.envelope.fadeIn = { frames, curve, shape };
    EditResult res;
    if (const auto n = render::outputFrames (next); frames > n)
        res.errors.push_back ({ "/envelope/fade_in/frames", "longer than the output (" + std::to_string (n) + " frames)" });
    return commit (std::move (next), "Fade In", std::move (res));
}

EditResult EditSession::setFadeOut (std::int64_t frames, Curve curve, std::optional<double> shape)
{
    Recipe next = current;
    next.envelope.fadeOut = { frames, curve, shape };
    EditResult res;
    if (const auto n = render::outputFrames (next); frames > n)
        res.errors.push_back ({ "/envelope/fade_out/frames", "longer than the output (" + std::to_string (n) + " frames)" });
    return commit (std::move (next), "Fade Out", std::move (res));
}

std::vector<std::string> EditSession::undoLabels() const
{
    std::vector<std::string> v;
    for (const auto& e : undoStack) v.push_back (e.label);
    return v;
}

std::vector<recipe::Recipe> EditSession::redoRecipes (std::size_t most) const
{
    std::vector<recipe::Recipe> v;
    for (auto it = redoStack.rbegin(); it != redoStack.rend() && v.size() < most; ++it) v.push_back (it->recipe);
    return v;
}

std::vector<std::string> EditSession::redoLabels() const
{
    std::vector<std::string> v;
    for (auto it = redoStack.rbegin(); it != redoStack.rend(); ++it) v.push_back (it->label);
    return v;
}

EditResult EditSession::setLoopCrossfade (std::int64_t frames, Curve curve)
{
    EditResult res;
    if (! current.loop.enabled) { res.errors.push_back ({ "/loop", "turn the loop on first" }); return res; }
    Recipe next = current;
    next.loop.crossfadeFrames = frames;
    next.loop.crossfadeCurve = curve;
    for (const auto& e : render::checkRenderable (next))
        if (e.code == "loop_crossfade_no_room") res.errors.push_back ({ "/loop/crossfade_frames", e.message });
    return commit (std::move (next), "Loop Crossfade", std::move (res));
}

EditResult EditSession::setTranspose (std::int64_t semitones, double cents)
{
    Recipe next = current;
    next.pitch.transposeSemitones = semitones;
    next.pitch.fineCents = cents == 0 ? 0.0 : cents;
    if (next.pitch.rootNote.hasValue() && next.pitch.targetNote.hasValue())
        next.pitch.targetNote = Nullable<std::int64_t>::of (next.pitch.rootNote.value->midi + semitones);
    return commit (std::move (next), "Transpose");
}

EditResult EditSession::setPitchMode (PitchMode mode)
{
    Recipe next = current;
    next.pitch.mode = mode;
    return commit (std::move (next), "Pitch Mode");
}

EditResult EditSession::setRootNote (std::optional<std::int64_t> midi, RootSource source)
{
    Recipe next = current;
    if (! midi)
    {
        next.pitch.rootNote = Nullable<RootNote>::null();
        next.pitch.targetNote = Nullable<std::int64_t>::null();
    }
    else
    {
        next.pitch.rootNote = Nullable<RootNote>::of ({ *midi, source });
        if (next.pitch.targetNote.hasValue()) next.pitch.targetNote = Nullable<std::int64_t>::of (*midi + next.pitch.transposeSemitones);
    }
    return commit (std::move (next), "Root Note");
}

EditResult EditSession::captureTargetNote (std::int64_t midi)
{
    EditResult res;
    if (! current.pitch.rootNote.hasValue()) { res.errors.push_back ({ "/pitch/root_note", "set the root note before capturing a pitch" }); return res; }
    Recipe next = current;
    next.pitch.targetNote = Nullable<std::int64_t>::of (midi);
    next.pitch.transposeSemitones = midi - current.pitch.rootNote.value->midi;
    return commit (std::move (next), "Capture Pitch", std::move (res));
}

EditResult EditSession::setGain (double db)
{
    Recipe next = current;
    next.level.gainDb = db == 0 ? 0.0 : db;
    return commit (std::move (next), "Gain");
}

EditResult EditSession::setPeakNormalise (std::optional<double> targetDb)
{
    Recipe next = current;
    if (targetDb) next.level.normalise = { NormaliseMode::peak, *targetDb, std::nullopt };
    else next.level.normalise = { NormaliseMode::none, std::nullopt, std::nullopt };
    return commit (std::move (next), targetDb ? "Normalise" : "Remove Normalise");
}

EditResult EditSession::replaceRecipe (Recipe next, const std::string& label)
{
    EditResult res;
    if (! (next.source == current.source))
    {
        res.errors.push_back ({ "/source", "the recipe is for another source" });
        return res;
    }
    std::vector<SliceMarker> keep;
    for (const auto& m : markers) if (m.frame > next.region.startFrame && m.frame < next.region.endFrame) keep.push_back (m);
    const bool slicesChange = keep != markers;
    const bool began = slicesChange && ! gesture;
    if (began) beginGesture (label);   // the recipe and the slices change in one step
    res = commit (std::move (next), label, std::move (res), false);   // a whole recipe is loaded as it is stored
    if (res.ok() && slicesChange)
    {
        setMarkers (std::move (keep));
        res.changed = true;
    }
    if (began) endGesture();
    return res;
}

EditResult EditSession::setNormalise (Normalise normalise)
{
    Recipe next = current;
    const bool on = normalise.mode != NormaliseMode::none;
    next.level.normalise = std::move (normalise);
    return commit (std::move (next), on ? "Normalise" : "Remove Normalise");
}

EditResult EditSession::setTime (Time time)
{
    Recipe next = current;
    next.time = std::move (time);
    return commit (std::move (next), "Time Stretch");
}

EditResult EditSession::clearTime()
{
    Recipe next = current;
    next.time = Time {};
    return commit (std::move (next), "Time Stretch Off");
}

EditResult EditSession::addEffect (Effect effect)
{
    Recipe next = current;
    next.effects.push_back (std::move (effect));
    return commit (std::move (next), "Add Effect");
}

EditResult EditSession::setEffectBypass (std::size_t index, bool bypass)
{
    EditResult res;
    if (index >= current.effects.size()) { res.errors.push_back ({ "/effects", "no such effect" }); return res; }
    Recipe next = current;
    next.effects[index].bypass = bypass;
    return commit (std::move (next), bypass ? "Bypass Effect" : "Effect On", std::move (res));
}

EditResult EditSession::moveEffect (std::size_t from, std::size_t to)
{
    EditResult res;
    if (from >= current.effects.size() || to >= current.effects.size()) { res.errors.push_back ({ "/effects", "no such effect" }); return res; }
    Recipe next = current;
    Effect e = next.effects[from];
    next.effects.erase (next.effects.begin() + (std::ptrdiff_t) from);
    next.effects.insert (next.effects.begin() + (std::ptrdiff_t) to, std::move (e));
    return commit (std::move (next), "Move Effect", std::move (res));
}

EditResult EditSession::removeEffect (std::size_t index)
{
    EditResult res;
    if (index >= current.effects.size()) { res.errors.push_back ({ "/effects", "no such effect" }); return res; }
    Recipe next = current;
    next.effects.erase (next.effects.begin() + (std::ptrdiff_t) index);
    return commit (std::move (next), "Remove Effect", std::move (res));
}

EditResult EditSession::setEffectParams (std::size_t index, EffectParams params)
{
    EditResult res;
    if (index >= current.effects.size()) { res.errors.push_back ({ "/effects", "no such effect" }); return res; }
    if (params.index() != current.effects[index].params.index())
    {
        res.errors.push_back ({ "/effects/" + std::to_string (index) + "/params", "an effect keeps its type (" + std::string (current.effects[index].type()) + ")" });
        return res;
    }
    Recipe next = current;
    next.effects[index].params = std::move (params);
    return commit (std::move (next), "Effect Settings", std::move (res));
}

} // namespace sv::editor
