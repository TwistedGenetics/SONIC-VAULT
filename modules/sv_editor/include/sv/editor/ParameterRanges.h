#pragma once
// The ranges the editor's parameter controls offer (fades, gain, the equaliser's bands, stereo width): the
// recipe schema's (schema/recipe.schema.json), as sv_recipe's validation checks them. No limit of the
// editor's own: a value inside these is valid, one outside is refused by validation with its reason, and
// a test probes validation at every bound (test_editor_params.cpp). Fade lengths are integer output
// frames from 0 (schema) up to the output's length (the renderer's fade_too_long rule, render::outputFrames).
#include <cstddef>

namespace sv::editor {

struct ParameterRange
{
    double lo = 0, hi = 0;
    constexpr bool contains (double v) const { return v >= lo && v <= hi; }
};

/** level.gain_db */
inline constexpr ParameterRange gainDbRange { -96, 48 };
/** envelope.fade_in.shape and fade_out.shape: the tension of the exponential and logarithmic curves. */
inline constexpr ParameterRange fadeShapeRange { -1, 1 };
/** An eq band's freq_hz (the renderer also refuses a band at or above the Nyquist frequency). */
inline constexpr ParameterRange eqFreqRange { 10, 30000 };
/** An eq band's gain_db (a high- or low-pass band has none in tg.eq.biquad/1: 0). */
inline constexpr ParameterRange eqGainRange { -36, 36 };
/** An eq band's q. */
inline constexpr ParameterRange eqQRange { 0.05, 40 };
/** At most this many bands in one eq effect. */
inline constexpr std::size_t eqMaxBands = 8;
/** time.source_bpm and target_bpm. */
inline constexpr ParameterRange tempoRange { 20, 999 };
/** time.ratio, as the Classic Akai style stretch takes it (dsp::akaiMinRatio, akaiMaxRatio; the schema allows more). */
inline constexpr ParameterRange stretchRange { 0.25, 4 };
/** time.akai.cycle_length: whole samples at 44.1 kHz. */
inline constexpr ParameterRange cycleRange { 20, 2000 };
/** stereo_width.width: 0 mono, 1 unchanged, 2 double the side. */
inline constexpr ParameterRange widthRange { 0, 2 };

} // namespace sv::editor
