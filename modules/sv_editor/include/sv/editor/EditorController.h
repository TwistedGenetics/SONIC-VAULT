#pragma once
// The editor's controller (no GUI code): it applies the editor window's commands to an EditSession and
// gives back what the window shows that the engine decides (the history, the region, slices, loop and
// fades, every stage row with its state and, where it cannot be used, the reason, the pitch and time
// modules, the effects chain, the renderer's refusals, the recipe id and the render key).
//
// The variant A window (sv_editor_gui, EditorWindowA) reports every action as an Event and does not edit
// recipes itself; EditorBinding (gui/EditorBinding.h) passes those Events here as Commands and puts the
// View back into the window. Keeping this part free of JUCE lets the editor suite test it in every
// configuration (GCC, clang, ASan/UBSan, TSan), not only where the GUI is built.
//
// Every edit is one undo step with a descriptive label ("Pitch +3 st", "Fade out 60 ms"): the controller
// wraps each command in an EditSession gesture. Switching a stage off that the recipe has no switch for
// (Region, Pitch, Loop, Fades, Gain, Normalise) writes the neutral value and remembers the old one, so
// switching it on again restores it; the remembered values are interface state, never in the recipe.
//
// The parameter controls (PB) set values with these commands, each one undo step labelled with the value:
//   fade-in, fade-out   a = output frames; text = "<curve>" or "<curve> <shape>" (the schema's curve names;
//                       the shape is kept only for exponential and logarithmic), empty = the curve as it is
//   gain                text = dB
//   eq-band             b = effect, a = band (the band count appends one), text = "<kind> <freq_hz> <gain_db> <q>"
//   eq-band-remove      b = effect, a = band
//   width               b = effect, text = the width (0..2)
//   filter              b = effect, text = "<shape> <cutoff_hz> <resonance> <slope>" (the schema's shape names; 0..1; 12 or 24)
//   transient           b = effect, text = "<attack_db> <sustain_db> <speed>" (-12..12, 0..1); refused while shaperHasControls is off
//   vintage             b = effect, text = "<machine> <drive> <mix>" (the schema's machine names; drive and mix 0..1)
//   time-mode           a = 3: the Classic Akai style on; 5: off (the others are not implemented)
//   time-set            text = "mode 0|1|2" (Classic, Revised, Hard), "from <bpm>", "to <bpm>", "ratio <r>" or "cycle <n>"
// Numbers are JSON number text (recipe::parseDouble; U+2212 is read as a minus). The ranges are the schema's
// (ParameterRanges.h): validation refuses a value outside them, with its reason. An edit that would make the
// renderer refuse the recipe for a new reason (a fade longer than the output, a band at or above Nyquist, a
// gain on a pass band) is refused with the renderer's message and changes nothing.
//
// Threading: message thread only, like EditSession. renderForAudition() may run on a worker from a copy
// of recipe() (Audition.h).
#include "sv/editor/EditSession.h"
#include "sv/editor/LoudnessText.h"
#include "sv/editor/ParameterRanges.h"
#include "sv/render/Renderer.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace sv::editor {

/** One action from the editor's interface: the window's Event (name, a, b, text) plus, where the
    window computed them, frames (the slice starts of "slices-detected"). Names are those of
    EditorWindowA::Event. */
struct Command
{
    std::string name;
    std::int64_t a = 0, b = 0;
    std::string text;
    std::vector<std::int64_t> frames;
    /** The same gesture as the previous command of this name (a drag of Start or End in progress, the
        sensitivity slider moving): it replaces that command's undo step instead of adding one, so a drag
        is one step from where it began to where it ended. */
    bool continues = false;
};

/** What applying a Command did. */
struct Applied
{
    /** recipe: the recipe or the slices changed (a new undo step, or an undo or redo); view: the command
        only changes what the window shows (zoom, lanes, selection); host: the library, the version
        store, the audio engine or the window's owner acts on it (save, export, play, note-on, ...);
        refused: the edit was refused (errors say why) and nothing changed; unknown: not a command. */
    enum class Kind { recipe, view, host, refused, unknown } kind = Kind::unknown;
    std::vector<std::string> errors;
    std::vector<std::string> notes;
};

/** A stage row of the processing rack (stages 1-4 and 7-10). */
struct StageView
{
    std::string number, name, value;
    bool on = false;
    bool toggleable = true;
    std::string unavailable;     // non-empty: it cannot be switched on, and why
};

/** An effect of the chain (stage 6), in order. */
struct EffectView
{
    std::string type, name, detail;   // type: the recipe's ("eq", "vintage_sampler", ...)
    bool bypassed = false;
    std::string unavailable;          // non-empty: renderer 0.3.0 refuses it (the renderer's message)
    std::string withoutControls;      // non-empty: it renders, but nothing here makes it, sets it or switches it on, and this says so (Review 10, decision 7)
    /** The parameter controls set it (an eq or a stereo width the renderer implements): its values. */
    bool editable = false;
    std::vector<recipe::EqBand> bands;      // eq: the bands, in order
    std::optional<double> width;            // stereo width: 0 mono, 1 unchanged, 2 double the side
    /** A vintage sampler's style (the recipe's machine name), drive and mix. */
    struct Vintage { std::string machine; double drive = 0, mix = 1; };
    std::optional<Vintage> vintage;
    /** The filter's shape (the recipe's name), and a shaper's values. */
    struct Filter { std::string shape; double cutoff = 1000, resonance = 0; int slope = 12; };
    std::optional<Filter> filter;
    struct Shaper { double attack = 0, sustain = 0, speed = 0.5; };
    std::optional<Shaper> shaper;
};

/** A fade's values (stage 8): output frames, the curve by its schema name, the tension when set. */
struct FadeValue
{
    std::int64_t frames = 0;
    std::string curve = "linear";
    std::optional<double> shape;
};

/** What the window shows that comes from the engine. Frames are source frames. */
struct EditorView
{
    std::vector<std::pair<std::string, std::string>> history;   // (title, detail): the opened state first
    int historyCurrent = 0;                                      // index of the current state
    std::string undoLabel, redoLabel;
    bool modified = false;

    std::string recipeId;            // SHA-256 of the canonical recipe
    std::string renderKey;           // renderKeyDigest of the default render, or "none (does not render)"
    std::vector<std::string> refusals;   // checkRenderable messages: why the recipe does not render

    std::int64_t regionStart = 0, regionEnd = 0;
    std::vector<std::int64_t> slices;    // slice starts: the region start, then the session's slices inside it
    double sourceBpm = 0;                // the beat grid's tempo (the recipe's, else the library's); 0 = none
    std::optional<std::pair<std::int64_t, std::int64_t>> loop, fadeIn, fadeOut;
    std::string fadeOutLabel = "Fade out";

    std::vector<StageView> stagesBefore, stagesAfter;   // 1, 2, 3, 3b, 4 and 7, 8, 9, 10
    std::int64_t semitones = 0;
    double cents = 0;
    bool pitchOn = true;
    int pitchMode = 0;               // 0 Repitch, 1 Keep length, 2 Keep formants
    std::string pitchUnavailable;    // when the recipe asks for a pitch mode renderer 0.3.0 refuses
    bool timeOn = false;
    int timeMode = 5;                // 0 Transparent, 1 Percussive, 2 Tonal, 3 Classic Akai, 4 Repitch, 5 Off
    double tempoFrom = 0, tempoTo = 0;   // the sound's tempo and the one it is heard at; 0: not known
    double timeRatio = 1;            // the length after stage 5b over the length before it
    int akaiMode = 0;                // 0 Classic, 1 Revised, 2 Hard
    std::int64_t akaiCycle = 0;      // samples at 44.1 kHz
    double secondsBefore = 0, secondsAfter = 0;   // the sound without stage 5b, and with it
    bool transients = true;
    std::string timeUnavailable;     // the renderer's refusal when a stretch it does not have is asked for
    std::vector<EffectView> effects;

    // the parameter controls' values (PB): fades, gain, and what bounds a fade
    FadeValue fadeInValue, fadeOutValue;
    double gainDb = 0;
    std::int64_t outputFrames = 0;   // the rendered length: the longest a fade may be (the renderer's fade_too_long)
    double sampleRate = 0;           // the output's rate (the source's: repitch keeps it)
};

class EditorController
{
public:
    /** `pcm` is the source as decoded (C1); it must match the recipe's source (rate, channels, frames),
        or EditSession throws. `pcmHash` is its PCM hash when the caller has it (EditorDocument hashes on
        the decode worker); empty: it is computed here, a pass over the whole source. It is checked
        against the recipe's. */
    EditorController (recipe::Recipe initial, std::shared_ptr<const render::SourcePcm> pcm, render::RenderOptions options = {},
                      std::string pcmHash = {});

    Applied apply (const Command&);
    /** Review 11, decision 7: what the person must be told BEFORE this command is applied, because its own switch cannot take it back: a filter or a
        transient shaper that is on is switched off. Empty for everything else. The interface asks with it, and applies the command only after a yes. */
    std::string warningBefore (const Command&) const;
    /** D-73 (Review 12, ruling 6): the person said yes to warningBefore (c), in the state the edit is in now. Call it before apply (c). From then on Redo, and a
        click forward in the history, repeat exactly this step (from this recipe to that one: same edit, stage, method and settings) without asking.
        A step that nobody said yes to, or the same switch in any other state, is asked about. Held for this open edit only, never saved. */
    void confirmed (const Command& c);
    /** The stage that warningBefore (c) is about ("filter"), empty when there is no warning. */
    std::string stageWarnedOf (const Command& c) const;
    EditorView view() const;
    /** D-74 (owner's decision D-75, 8): what Turn Down to Fit would set, from the peak of the edit as it is now. It refuses, with the reason, while the peak is being
        measured, belongs to another state of the edit or is not known; when nothing is over; while Normalise is on; and below the lowest Gain. */
    Fit fit (const Headroom&) const;
    /** Sets the ordinary Gain so that the sample peak is fitPeakDb: exactly one undo step. Only ever a person's own command. Refused as fit() says, changing nothing. */
    Applied turnDownToFit (const Headroom&);
    /** Replaces the recipe with another of the same source (a saved version opened again): one undo
        step labelled `label`. The remembered values of switched-off stages are forgotten. */
    Applied openRecipe (recipe::Recipe r, const std::string& label);

    EditSession& session() { return edit; }
    const EditSession& session() const { return edit; }
    const recipe::Recipe& recipe() const { return edit.recipe(); }
    std::shared_ptr<const render::SourcePcm> pcm() const { return source; }
    /** The source's info for C4 (keyFor): rate, channels, frames and the PCM hash computed here. */
    const render::PcmInfo& pcmInfo() const { return info; }

    /** The processed sample for "A · Processed" (renderAudio of the current recipe, float64), or the
        renderer's error. The original ("B · Original") is pcm() itself. */
    Result<render::RenderedAudio> renderForAudition (render::CancelCheck cancelled = {}) const;

    /** The first history step's title (the host's, e.g. "Opened version 3"). */
    void setOpenedLabel (std::string title) { opened = std::move (title); }
    /** The source's tempo from the library (its known `bpm` attribute), for the beat grid when the recipe
        sets none (recipe.time.sourceBpm comes first). */
    void setSourceTempo (std::optional<double> bpm) { sourceTempo = bpm; }
    /** The Source stage's words when the audio is the recipe's. A new edit is always made from the audio just read, so that alone proves
        nothing about the file: the document says what it compared (D-62). */
    void setSourceNote (std::string note) { sourceNote = std::move (note); }
    /** The beat grid's tempo: the recipe's source tempo, else the library's; none = no beat grid. */
    std::optional<double> beatGridTempo() const;

    /** The settings of the render key shown (as rendered, 24-bit WAV, no dither). */
    static render::RenderSettings defaultSettings() { return {}; }

private:
    Applied applyCommand (const Command&);
    /** A stage without controls that a command would switch off, and the recipes before and after that step. */
    struct SwitchOff { std::string stage, from, to; };
    std::vector<SwitchOff> switchesOff (const Command&) const;
    std::set<std::pair<std::string, std::string>> confirmedOffs;     // recipe hashes: before, after
    Applied applyEdit (const std::string& label, const std::function<EditResult()>& edit);
    Applied stage (const std::string& number, bool on);
    Applied parameter (const Command&);
    Applied time (const Command&);
    /** The Classic Akai style as the window switches it on: as it was, else from the known tempo to itself, else ratio 1. */
    recipe::Time akaiTime() const;
    /** The renderer's messages for `probe` that it does not give for the current recipe. */
    std::vector<std::string> newRefusals (const recipe::Recipe& probe) const;

    EditSession edit;
    std::shared_ptr<const render::SourcePcm> source;
    render::RenderOptions options;
    std::string opened = "Opened";
    render::PcmInfo info;
    std::optional<double> sourceTempo;
    std::string sourceNote = "verified at opening";
    // values remembered when a stage without a switch in the recipe is switched off (interface state)
    std::optional<std::pair<std::int64_t, std::int64_t>> savedRegion;
    std::optional<std::pair<std::int64_t, double>> savedPitch;
    std::optional<recipe::Loop> savedLoop;
    std::optional<recipe::Time> savedTime;
    std::optional<std::pair<recipe::Fade, recipe::Fade>> savedFades;
    std::optional<double> savedGain;
    std::optional<recipe::Normalise> savedNormalise;
    bool pitchBypassed = false;
    std::string gestureName;                  // the command a continuing Command must repeat
    std::optional<std::size_t> gestureDepth;  // the undo depth before that gesture began
    std::shared_ptr<const EditSession::RedoSteps> gestureRedo;   // and the redo steps
};

/** "1,000 Hz", "62.5 Hz": a filter's cut-off. */
std::string cutoffText (double hz);
/** "62,264": a frame count with thousands separators (the window's number style). */
std::string groupedNumber (std::int64_t);

} // namespace sv::editor
