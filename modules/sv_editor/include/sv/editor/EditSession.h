#pragma once
// The editing session of one virtual sample (no GUI code; SHARED-ARCHITECTURE §2). It owns the current
// recipe and the in-session undo history, maps editor commands to recipe stages, and holds the
// selection (interface state, never part of the recipe or its hash).
//
// Every edit makes a new, validated recipe (ADR-0003); an edit that would make the recipe invalid is
// refused with the reasons and changes nothing. Undo and redo restore exact recipe states (the same
// canonical bytes and hash). Drags are gestures: everything between beginGesture and endGesture is
// one undo step. Positions are source frames for markers, loops and the selection, and output frames
// for fades (doc 09).
//
// Threading: a message-thread object, not shared. The PCM it reads (zero crossings, silence) is an
// immutable buffer decoded off the message thread; rendering for audition runs on a worker from a
// copy of recipe() (see Audition.h).
#include "sv/dsp/Onsets.h"
#include "sv/dsp/ZeroCrossing.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::editor {

/** Selection in source frames, [start, end). Interface state. */
struct Selection
{
    std::int64_t start = 0, end = 0;
    bool empty() const { return end <= start; }
    bool operator== (const Selection&) const = default;
};

/** Snap a position to the nearest zero crossing within maxDistance frames (tg.zero-crossing/1). */
struct Snap
{
    std::int64_t maxDistance = 0;      // 0 = no snapping
    dsp::Slope slope = dsp::Slope::any;
};

/** A slice marker (D-40, ADR-0031): where a slice starts in source frames, what placed it, and the
    virtual sample made from its slice; one row of virtual_slices. Rule 4: detection never removes or
    moves a marker placed by the user or one that has a slice. */
struct SliceMarker
{
    std::int64_t frame = 0;
    std::string detector = "user";             // "user", "beat_grid", "equal" or a method id ("tg.onset.flux/1")
    std::optional<double> sensitivity;         // 0..1: the detection's setting, when detected
    std::optional<double> strength;            // 0..1: an onset's strength
    std::optional<std::int64_t> sliceId;       // virtual_samples.id of the slice made from it
    /** Detection keeps it where it is: placed by the user, or it has a slice. */
    bool kept() const { return detector == "user" || sliceId.has_value(); }
    bool operator== (const SliceMarker&) const = default;
};

/** An automatic slicing (detectSlices, sliceBeatGrid, sliceEqual). */
struct SliceDetection
{
    enum class Method { onsets, beatGrid, equal } method = Method::onsets;
    dsp::OnsetParams onsets;                    // onsets: tg.onset.flux/1's settings
    double bpm = 0;                             // beat grid: the tempo, from the region start
    int perBeat = 2;                            // beat grid: slices per beat (2 = eighth notes)
    int count = 1;                              // equal: the number of slices in the region
    std::int64_t snapBack = 0;                  // move each new marker back to a zero crossing within this many frames
    dsp::Slope slope = dsp::Slope::any;
    /** New markers closer than this to a kept one are dropped (onsets: onsets.minGapMs instead). */
    double keepApartMs = 30.0;
    static constexpr const char* beatGridId = "beat_grid";
    static constexpr const char* equalId = "equal";
};

/** A newly detected onset closer to the region start than the detector's own minimum gap belongs to the first slice: it starts
    no slice of its own (a hit on the region start gave a first slice of one frame). Detections only: markers that are stored or
    placed by hand are never judged by this. */
inline bool onsetInFirstSlice (std::int64_t onset, std::int64_t regionStart, double sampleRate, double minGapMs)
{
    return onset - regionStart < (std::int64_t) std::llround (minGapMs / 1000.0 * sampleRate);
}

struct EditResult
{
    bool changed = false;                          // the recipe changed (a new state)
    std::vector<recipe::Diagnostic> errors;        // why the edit was refused (recipe unchanged)
    std::optional<std::int64_t> snappedTo;         // where a snapped position landed
    std::vector<std::string> notes;                // e.g. "fade-out shortened to fit the new region"
    bool ok() const { return errors.empty(); }
};

class EditSession
{
public:
    static constexpr std::size_t maxUndoSteps = 500;

    /** `pcm` may be null (no zero-crossing or silence tools); when given it must match the recipe's
        source (rate, channels, frames). */
    explicit EditSession (recipe::Recipe initial, std::shared_ptr<const render::SourcePcm> pcm = nullptr);

    const recipe::Recipe& recipe() const { return current; }
    std::string recipeHash() const { return recipe::recipeHash (current); }
    /** Differs from the recipe last saved (or opened). */
    bool isModified() const;
    void markSaved();
    /** What the library has now, when that changed under the editor (D-63): the recipe's hash, empty when the sample is no longer there; and its
        markers. The edit itself stays as it is, and so does the history. */
    void savedRecipeIs (std::string hash) { savedHash = std::move (hash); }
    void savedMarkersAre (std::vector<SliceMarker> m) { savedMarkers = std::move (m); }

    // ---- undo and redo -------------------------------------------------------------------------
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    std::string undoLabel() const { return canUndo() ? undoStack.back().label : std::string(); }
    std::string redoLabel() const { return canRedo() ? redoStack.back().label : std::string(); }
    bool undo();
    bool redo();
    /** The redo steps, to be put back when a gesture ends where it began: that is no edit, so it takes none away. Only
        for the state they were taken in. */
    struct RedoSteps;
    std::shared_ptr<const RedoSteps> redoSteps() const;
    void restoreRedo (const std::shared_ptr<const RedoSteps>& steps);
    std::size_t undoDepth() const { return undoStack.size(); }
    /** The history for display: labels of the undo steps (oldest first) and of the redo steps (next first). */
    std::vector<std::string> undoLabels() const;
    std::vector<std::string> redoLabels() const;
    /** The recipes that Redo would bring, next first, at most `most` of them. */
    std::vector<recipe::Recipe> redoRecipes (std::size_t most) const;

    /** Everything until endGesture() is one undo step (marker drags, fade handles). */
    void beginGesture (std::string label);
    void endGesture();
    /** Ends the gesture by restoring the state before it (recipe and slices), with no undo step: an edit
        made of several steps whose last one was refused leaves nothing behind. */
    void cancelGesture();
    bool inGesture() const { return gesture.has_value(); }

    // ---- selection (not in the recipe) -----------------------------------------------------------
    void setSelection (std::int64_t a, std::int64_t b);   // ordered and clamped to the source
    void selectAll();
    void clearSelection() { sel = {}; }
    Selection selection() const { return sel; }

    // ---- edits -> recipe stages ------------------------------------------------------------------
    /** Stage 2: start marker (trim the head). */
    EditResult setStartMarker (std::int64_t sourceFrame, Snap = {});
    /** Stage 2: end marker (exclusive; trim the tail). */
    EditResult setEndMarker (std::int64_t sourceFrame, Snap = {});
    /** Stage 2: crop to the selection. */
    EditResult cropToSelection (Snap = {});
    /** Stage 2: the whole source again. */
    EditResult resetRegion();
    /** Stage 2: trim leading and trailing frames whose every channel is at or below thresholdDb
        (dBFS). Refused when everything is below it. */
    EditResult trimSilence (double thresholdDb, Snap = {});
    /** Stage 4. */
    EditResult setReverse (bool reverse);
    /** Stage 7: loop points in source frames, inside the region. */
    EditResult setLoop (std::int64_t start, std::int64_t end, recipe::LoopMode = recipe::LoopMode::forward, Snap = {});
    EditResult loopSelection (Snap = {});
    EditResult clearLoop();
    /** Stage 8: fades in output frames; shape only for exponential and logarithmic. */
    EditResult setFadeIn (std::int64_t frames, recipe::Curve curve, std::optional<double> shape = std::nullopt);
    EditResult setFadeOut (std::int64_t frames, recipe::Curve curve, std::optional<double> shape = std::nullopt);
    /** Stage 7: baked crossfade at the loop end (source frames; the loop must be on). Refused when it
        does not fit in the rendered order. */
    EditResult setLoopCrossfade (std::int64_t frames, recipe::Curve curve);
    /** The longest crossfade, at most `wanted`, that the recipe's loop has room for (0: none), in source frames. */
    static std::int64_t fittingCrossfade (recipe::Recipe r, std::int64_t wanted);
    /** Stage 5a (repitch). The renderer uses transpose and cents only; when a target note is shown it
        is kept equal to root + transpose (doc 09 §4.2). */
    EditResult setTranspose (std::int64_t semitones, double cents);
    /** Stage 5a's mode (repitch, or shift keeping the length or the formants, which renderer 0.3.0
        refuses: the recipe may still ask for them, e.g. by import). */
    EditResult setPitchMode (recipe::PitchMode mode);
    /** The assigned root note (nullopt = none, which also clears the target note). */
    EditResult setRootNote (std::optional<std::int64_t> midi, recipe::RootSource source = recipe::RootSource::user);
    /** "Capture pitch" (doc 11 §1.4): the explicitly captured played note becomes the target note and
        sets the transposition. Needs a root note. The auditioned note is never stored otherwise. */
    EditResult captureTargetNote (std::int64_t midi);
    /** Stage 9. */
    EditResult setGain (double db);
    /** Stage 10: peak normalisation to targetDb (dBFS), or none. */
    EditResult setPeakNormalise (std::optional<double> targetDb);
    /** The editor's default peak-normalise target (Review 02, E-115): -0.3 dBFS. The recipe stores it
        explicitly (no hidden default in the recipe). */
    static constexpr double defaultPeakNormaliseDb = -0.3;
    /** "Normalise" with the default target. */
    EditResult normaliseToDefaultPeak() { return setPeakNormalise (defaultPeakNormaliseDb); }
    /** The whole recipe replaced by another of the same source (a saved version opened again): one undo
        step. Refused when its source (sample, audio hash, rate, channels, frames) is not this one's.
        Slices are kept where they lie inside the new region. */
    EditResult replaceRecipe (recipe::Recipe next, const std::string& label = "Open Version");
    /** Stage 10 restored exactly as it was (any mode), e.g. switching a normalisation back on. */
    EditResult setNormalise (recipe::Normalise normalise);
    /** Stage 5b as given (the Classic Akai style: ratio, tempo or frames). */
    EditResult setTime (recipe::Time time);
    /** Stage 5b off: time.mode none and no other time member (a recipe that asked for a stretch
        renderer 0.3.0 refuses renders again). */
    EditResult clearTime();

    // ---- stage 6 (effects chain, in order) ---------------------------------------------------------
    /** Appends an effect; its id must be unique in the chain (validation). */
    EditResult addEffect (recipe::Effect effect);
    EditResult setEffectBypass (std::size_t index, bool bypass);
    /** Moves the effect at `from` to position `to` (both indices into the current chain). */
    EditResult moveEffect (std::size_t from, std::size_t to);
    EditResult removeEffect (std::size_t index);
    /** The parameters of the effect at `index` (its id, algorithm, bypass and label stay). Refused when
        they are another effect type's: an effect keeps its type. */
    EditResult setEffectParams (std::size_t index, recipe::EffectParams params);

    // ---- breakbeat slicing (slice points are session state, kept in the undo history; each slice
    //      becomes its own recipe, i.e. a virtual slice) --------------------------------------------
    /** Slice starts in source frames, sorted, strictly inside the region (the region start is the
        first slice and is implicit). */
    const std::vector<std::int64_t>& slices() const { return slicePoints; }
    /** The same markers with what placed them and the slices made from them (slices()[i] = sliceMarkers()[i].frame). */
    const std::vector<SliceMarker>& sliceMarkers() const { return markers; }

    // Automatic slicing (D-40). Each replaces the markers it placed before, never one that is kept()
    // (placed by the user, or with a slice: rule 4, ADR-0031); a new marker closer than keepApartMs to a
    // kept one is dropped. One undo step each.
    /** What `d` would leave, rule 4 applied, without changing anything; refusals in `why`. */
    std::vector<SliceMarker> plannedSlices (const SliceDetection& d, EditResult& why) const;
    EditResult applySlices (const SliceDetection& d, const std::string& label = "Detect Slices");
    /** Onsets in the region (tg.onset.flux/1), each moved back to a zero crossing within snapBack frames
        (0 = not moved). Requires PCM. */
    EditResult detectSlices (const dsp::OnsetParams& params = {}, std::int64_t snapBack = 0, dsp::Slope slope = dsp::Slope::any);
    /** A marker every 60 / (bpm x perBeat) seconds from the region start (beat_grid), each at the nearest
        frame to its exact position (no drift). Refused without a tempo (bpm <= 0). */
    EditResult sliceBeatGrid (double bpm, int perBeat = 2, std::int64_t snapBack = 0, dsp::Slope slope = dsp::Slope::any);
    /** `count` slices of equal length (equal): markers at the nearest frame to start + k x length / count;
        the slices' lengths differ by one frame at most. */
    EditResult sliceEqual (int count, std::int64_t snapBack = 0, dsp::Slope slope = dsp::Slope::any);

    /** A marker placed by the user. */
    EditResult addSlice (std::int64_t sourceFrame, std::int64_t snapBack = 0);
    /** Moves a marker; it becomes the user's (detection keeps it there). A marker with a slice keeps its
        link: the slice is not rewritten (ADR-0031; a new version of it is offered by the host). */
    EditResult moveSlice (std::size_t index, std::int64_t sourceFrame, std::int64_t snapBack = 0);
    /** Removes a marker; refused for one that has a slice (the slice would lose its marker). */
    EditResult removeSlice (std::size_t index);
    /** Removes every marker without a slice. */
    EditResult clearSlices();
    /** Replaces the markers that are not kept() by `starts` (placed by the user unless `detector` names a
        detection), sorted, duplicates dropped, each strictly inside the region, or refused. */
    EditResult replaceSlices (std::vector<std::int64_t> starts, const std::string& label = "Set Slices", const std::string& detector = "user");
    /** The markers as saved with the sample (opening it): no undo step, the history is unchanged. Refused
        unless each lies strictly inside the region, in order, without duplicates. */
    EditResult loadSliceMarkers (std::vector<SliceMarker> saved);
    /** The virtual sample made from each slice, as sliceRecipes() numbers them: [0] the region start's
        slice, [i + 1] marker i's. */
    std::vector<std::optional<std::int64_t>> sliceIds() const;
    /** Records the slices made (or found linked in the library), numbered as sliceIds(): no undo step
        (making slices is a library command, undone there). */
    void setSliceIds (const std::vector<std::optional<std::int64_t>>& ids);
    /** The markers differ from those last loaded or saved (frames, what placed them); not the links. */
    bool slicesModified() const;
    void markSlicesSaved();
    /** One recipe per slice of the current recipe: region [slice start, next slice start) (the last
        ends at the region end), loop off, fades shortened to fit; every other stage as the current
        recipe (a stretch to a number of frames becomes the ratio it is for the whole region). Slices outside the current region are ignored. */
    std::vector<recipe::Recipe> sliceRecipes() const;

    /** Zero crossing near a source frame (requires PCM). */
    std::optional<std::int64_t> nearestZeroCrossing (std::int64_t sourceFrame, Snap snap) const;

private:
    struct Entry { std::string label; recipe::Recipe recipe; std::vector<SliceMarker> slices; };
    /** One undo step. `fit` (every edit but loading a whole recipe): what the edit leaves too long is shortened in the same step (D-59):
        the fades when the sound becomes shorter, a loop crossfade the edit itself did not set when it has less room. */
    EditResult commit (recipe::Recipe next, const std::string& label, EditResult result = {}, bool fit = true);
    void fitToEdit (recipe::Recipe& next, EditResult& result) const;
    EditResult commitSlices (std::vector<SliceMarker> next, const std::string& label, EditResult result = {});
    void setMarkers (std::vector<SliceMarker> next);   // markers and slicePoints together
    std::int64_t snappedBack (std::int64_t frame, std::int64_t snapBack, dsp::Slope slope, EditResult& result) const;
    std::int64_t snapped (std::int64_t frame, Snap snap, EditResult& result) const;
    void fitFades (recipe::Recipe& r, EditResult& result) const;
    void followCrop (recipe::Recipe& next) const;     // a break fitted by slices: its points for the new crop
    void pushUndo (Entry e);

    recipe::Recipe current;
    std::string savedHash;
    std::shared_ptr<const render::SourcePcm> pcm;
    std::vector<const float*> channelPtrs;
    std::vector<Entry> undoStack, redoStack;
    std::optional<Entry> gesture;   // state before the gesture, with its label
    Selection sel;
    std::vector<SliceMarker> markers;
    std::vector<std::int64_t> slicePoints;   // markers' frames
    std::optional<std::int64_t> startSlice;  // the virtual sample made from the region start's slice
    std::vector<SliceMarker> savedMarkers;   // as last loaded or saved
};

struct EditSession::RedoSteps { std::vector<Entry> steps; };

} // namespace sv::editor
