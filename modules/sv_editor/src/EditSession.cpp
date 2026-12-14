#include "sv/editor/EditSession.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>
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

EditResult EditSession::commit (Recipe next, const std::string& label, EditResult result)
{
    if (! result.errors.empty()) return result;
    result.errors = validate (next);
    if (! result.errors.empty()) return result;
    if (canonicalJson (next) == canonicalJson (current)) return result;   // nothing changed: no new state
    if (! gesture)
    {
        pushUndo ({ label, current, slicePoints });
        redoStack.clear();
    }
    current = std::move (next);
    result.changed = true;
    return result;
}

EditResult EditSession::commitSlices (std::vector<std::int64_t> next, const std::string& label, EditResult result)
{
    if (! result.errors.empty()) return result;
    std::sort (next.begin(), next.end());
    next.erase (std::unique (next.begin(), next.end()), next.end());
    for (auto p : next)
        if (p <= current.region.startFrame || p >= current.region.endFrame)
        {
            result.errors.push_back ({ "", "a slice must lie inside the region (" + std::to_string (p) + ")" });
            return result;
        }
    if (next == slicePoints) return result;
    if (! gesture)
    {
        pushUndo ({ label, current, slicePoints });
        redoStack.clear();
    }
    slicePoints = std::move (next);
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

EditResult EditSession::detectSlices (const dsp::OnsetParams& params, std::int64_t snapBack, dsp::Slope slope)
{
    EditResult res;
    if (! pcm) { res.errors.push_back ({ "", "the audio is not loaded" }); return res; }
    const dsp::PlanarView v { channelPtrs.data(), (int) channelPtrs.size(), pcm->frames() };
    std::vector<std::int64_t> next;
    for (const auto& o : dsp::detectOnsets (v, pcm->sampleRate, params))
    {
        const auto p = snapBack > 0 ? dsp::snapBackToZeroCrossing (v, o.frame, snapBack, slope) : o.frame;
        if (p > current.region.startFrame && p < current.region.endFrame) next.push_back (p);
    }
    res.notes.push_back (std::to_string (next.size() + 1) + " slices (" + std::string (dsp::onsetMethodVersion) + ")");
    return commitSlices (std::move (next), "Detect Slices", std::move (res));
}

EditResult EditSession::addSlice (std::int64_t frame, std::int64_t snapBack)
{
    EditResult res;
    auto next = slicePoints;
    next.push_back (snappedBack (frame, snapBack, dsp::Slope::any, res));
    return commitSlices (std::move (next), "Add Slice", std::move (res));
}

EditResult EditSession::moveSlice (std::size_t index, std::int64_t frame, std::int64_t snapBack)
{
    EditResult res;
    if (index >= slicePoints.size()) { res.errors.push_back ({ "", "no such slice" }); return res; }
    auto next = slicePoints;
    next[index] = snappedBack (frame, snapBack, dsp::Slope::any, res);
    return commitSlices (std::move (next), "Move Slice", std::move (res));
}

EditResult EditSession::removeSlice (std::size_t index)
{
    EditResult res;
    if (index >= slicePoints.size()) { res.errors.push_back ({ "", "no such slice" }); return res; }
    auto next = slicePoints;
    next.erase (next.begin() + (std::ptrdiff_t) index);
    return commitSlices (std::move (next), "Remove Slice", std::move (res));
}

EditResult EditSession::clearSlices() { return commitSlices ({}, "Clear Slices"); }

EditResult EditSession::replaceSlices (std::vector<std::int64_t> starts, const std::string& label)
{
    return commitSlices (std::move (starts), label);
}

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
    redoStack.push_back ({ e.label, current, slicePoints });
    current = std::move (e.recipe);
    slicePoints = std::move (e.slices);
    return true;
}

bool EditSession::redo()
{
    if (gesture) endGesture();
    if (redoStack.empty()) return false;
    Entry e = std::move (redoStack.back());
    redoStack.pop_back();
    undoStack.push_back ({ e.label, current, slicePoints });
    current = std::move (e.recipe);
    slicePoints = std::move (e.slices);
    return true;
}

void EditSession::beginGesture (std::string label)
{
    if (gesture) endGesture();
    gesture = Entry { std::move (label), current, slicePoints };
}

void EditSession::endGesture()
{
    if (! gesture) return;
    Entry before = std::move (*gesture);
    gesture.reset();
    if (canonicalJson (before.recipe) == canonicalJson (current) && before.slices == slicePoints) return;   // a drag that ended where it began
    pushUndo (std::move (before));
    redoStack.clear();
}

void EditSession::cancelGesture()
{
    if (! gesture) return;
    current = std::move (gesture->recipe);
    slicePoints = std::move (gesture->slices);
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
// edit (one undo step), so the recipe stays renderable.
void EditSession::fitFades (Recipe& r, EditResult& result) const
{
    const std::int64_t n = r.region.endFrame - r.region.startFrame;
    if (n <= 0) return;
    if (r.envelope.fadeIn.frames > n) { r.envelope.fadeIn.frames = n; result.notes.push_back ("fade-in shortened to fit the region"); }
    if (r.envelope.fadeOut.frames > n) { r.envelope.fadeOut.frames = n; result.notes.push_back ("fade-out shortened to fit the region"); }
}

EditResult EditSession::setStartMarker (std::int64_t frame, Snap snap)
{
    EditResult res;
    Recipe next = current;
    next.region.startFrame = snapped (frame, snap, res);
    fitFades (next, res);
    return commit (std::move (next), "Set Start", std::move (res));
}

EditResult EditSession::setEndMarker (std::int64_t frame, Snap snap)
{
    EditResult res;
    Recipe next = current;
    next.region.endFrame = snapped (frame, snap, res);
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
    fitFades (next, res);
    return commit (std::move (next), "Crop", std::move (res));
}

EditResult EditSession::resetRegion()
{
    EditResult res;
    Recipe next = current;
    next.region.startFrame = 0;
    next.region.endFrame = current.source.frames;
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
    if (frames > next.region.endFrame - next.region.startFrame)
        res.errors.push_back ({ "/envelope/fade_in/frames", "longer than the region" });
    return commit (std::move (next), "Fade In", std::move (res));
}

EditResult EditSession::setFadeOut (std::int64_t frames, Curve curve, std::optional<double> shape)
{
    Recipe next = current;
    next.envelope.fadeOut = { frames, curve, shape };
    EditResult res;
    if (frames > next.region.endFrame - next.region.startFrame)
        res.errors.push_back ({ "/envelope/fade_out/frames", "longer than the region" });
    return commit (std::move (next), "Fade Out", std::move (res));
}

std::vector<std::string> EditSession::undoLabels() const
{
    std::vector<std::string> v;
    for (const auto& e : undoStack) v.push_back (e.label);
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
    std::vector<std::int64_t> keep;
    for (auto p : slicePoints) if (p > next.region.startFrame && p < next.region.endFrame) keep.push_back (p);
    const bool slicesChange = keep != slicePoints;
    const bool began = slicesChange && ! gesture;
    if (began) beginGesture (label);   // the recipe and the slices change in one step
    res = commit (std::move (next), label, std::move (res));
    if (res.ok() && slicesChange)
    {
        slicePoints = std::move (keep);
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

} // namespace sv::editor
