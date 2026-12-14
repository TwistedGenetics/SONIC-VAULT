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

    // ---- undo and redo -------------------------------------------------------------------------
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    std::string undoLabel() const { return canUndo() ? undoStack.back().label : std::string(); }
    std::string redoLabel() const { return canRedo() ? redoStack.back().label : std::string(); }
    bool undo();
    bool redo();
    /** Drops every redo step (a gesture replaced by the controller ended where it began). */
    void discardRedo() { redoStack.clear(); }
    std::size_t undoDepth() const { return undoStack.size(); }
    /** The history for display: labels of the undo steps (oldest first) and of the redo steps (next first). */
    std::vector<std::string> undoLabels() const;
    std::vector<std::string> redoLabels() const;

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
    /** Stage 5b off: time.mode none and no other time member (a recipe that asked for a stretch, which
        renderer 0.3.0 refuses, renders again). */
    EditResult clearTime();

    // ---- stage 6 (effects chain, in order) ---------------------------------------------------------
    /** Appends an effect; its id must be unique in the chain (validation). */
    EditResult addEffect (recipe::Effect effect);
    EditResult setEffectBypass (std::size_t index, bool bypass);
    /** Moves the effect at `from` to position `to` (both indices into the current chain). */
    EditResult moveEffect (std::size_t from, std::size_t to);
    EditResult removeEffect (std::size_t index);

    // ---- breakbeat slicing (slice points are session state, kept in the undo history; each slice
    //      becomes its own recipe, i.e. a virtual slice) --------------------------------------------
    /** Slice starts in source frames, sorted, strictly inside the region (the region start is the
        first slice and is implicit). */
    const std::vector<std::int64_t>& slices() const { return slicePoints; }
    /** Replaces the slices with the onsets found in the region (tg.onset.flux/1), each moved back to
        a zero crossing within snapBack frames (0 = not moved). One undo step. Requires PCM. */
    EditResult detectSlices (const dsp::OnsetParams& params = {}, std::int64_t snapBack = 0, dsp::Slope slope = dsp::Slope::any);
    EditResult addSlice (std::int64_t sourceFrame, std::int64_t snapBack = 0);
    EditResult moveSlice (std::size_t index, std::int64_t sourceFrame, std::int64_t snapBack = 0);
    EditResult removeSlice (std::size_t index);
    EditResult clearSlices();
    /** Replaces every slice at once (beat-grid or equal slicing computed by the interface, or a detection
        made elsewhere): sorted, duplicates dropped, each strictly inside the region, or refused. One
        undo step. */
    EditResult replaceSlices (std::vector<std::int64_t> starts, const std::string& label = "Set Slices");
    /** One recipe per slice of the current recipe: region [slice start, next slice start) (the last
        ends at the region end), loop off, fades shortened to fit; every other stage as the current
        recipe. Slices outside the current region are ignored. */
    std::vector<recipe::Recipe> sliceRecipes() const;

    /** Zero crossing near a source frame (requires PCM). */
    std::optional<std::int64_t> nearestZeroCrossing (std::int64_t sourceFrame, Snap snap) const;

private:
    struct Entry { std::string label; recipe::Recipe recipe; std::vector<std::int64_t> slices; };
    EditResult commit (recipe::Recipe next, const std::string& label, EditResult result = {});
    EditResult commitSlices (std::vector<std::int64_t> next, const std::string& label, EditResult result = {});
    std::int64_t snappedBack (std::int64_t frame, std::int64_t snapBack, dsp::Slope slope, EditResult& result) const;
    std::int64_t snapped (std::int64_t frame, Snap snap, EditResult& result) const;
    void fitFades (recipe::Recipe& r, EditResult& result) const;
    void pushUndo (Entry e);

    recipe::Recipe current;
    std::string savedHash;
    std::shared_ptr<const render::SourcePcm> pcm;
    std::vector<const float*> channelPtrs;
    std::vector<Entry> undoStack, redoStack;
    std::optional<Entry> gesture;   // state before the gesture, with its label
    Selection sel;
    std::vector<std::int64_t> slicePoints;
};

} // namespace sv::editor
