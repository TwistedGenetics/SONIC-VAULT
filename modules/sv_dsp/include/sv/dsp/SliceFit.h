#pragma once
// Break to tempo by slices, method tg.slicefit/1 (docs/research/editor/SLICEFIT-SPEC.md, ADR-0041): every slice keeps its
// sound and pitch and moves to its place at the new tempo. A slot shorter than the slice cuts it with a 3 ms fade; a longer
// one is left silent (tail gap) or filled with the slice's end, backwards and forwards, falling in level (tail repeat).
// Method tg.slicefit/2 (SLICEFIT2-SPEC.md) differs only where a slot is longer than its slice: the last 15 ms of the slice's sound fade out before
// the silence, and the repeated tail turns by a 15 ms cross-fade and falls faster. Version 1 stays as it was, frame for frame.
// The start of a slice is never changed. All positions depend on the points, the ratio and the rate only.
//
// Offline, whole buffer; not for the audio thread. Everything is checked before the first output frame: a refusal or a
// cancellation leaves the caller's output as it was.
#include "sv/core/Result.h"
#include <cstdint>
#include <vector>

namespace sv::dsp {

inline constexpr const char* sliceFitMethod = "tg.slicefit/1";
inline constexpr const char* sliceFitMethod2 = "tg.slicefit/2";
inline constexpr std::int64_t sliceFitMaxSlices = 4096;
inline constexpr double sliceFitMinRatio = 0.5, sliceFitMaxRatio = 2.0;

enum class SliceTail { gap, repeat };

struct SliceFitRequest
{
    std::int64_t sampleRate = 0;
    std::int64_t frames = 0;                  // of the region
    double ratio = 1;                         // output length / input length
    std::vector<std::int64_t> starts;         // slice starts from the region start: 0 first, strictly ascending, < frames
    SliceTail tail = SliceTail::gap;
    int version = 1;                          // of the method: 1 or 2
};

/** What happens to one slice. All frames; ends exclusive. */
struct SliceFitSlice
{
    std::int64_t source = 0, material = 0;    // s_i, m_i
    std::int64_t output = 0, slot = 0;        // o_i, d_i
    std::int64_t copied = 0;                  // frames copied from the source at the start of the slot, before any fade gain
    std::int64_t fade = 0;                    // length of the fade-out
    std::int64_t sounding = 0;                // frames of the slot up to the end of the fade (or of the copy); silence after them
    std::int64_t leg = 0;                     // the repeated tail: L of version 1, T of version 2; 0 = no tail
    std::int64_t cross = 0;                   // version 2: X of the turns. The slice is untouched up to material - cross
};

struct SliceFitPlan
{
    std::int64_t frames = 0, outputFrames = 0, fadeFrames = 0;   // n, N, F
    bool bypass = false;                                         // ratio 1
    std::vector<SliceFitSlice> slices;
};

/** F: round-half-even (rate x 3 / 1000), in integers. */
std::int64_t sliceFitFadeFrames (std::int64_t sampleRate);
/** X of version 2: round-half-even (rate x 15 / 1000), in integers. */
std::int64_t sliceFitTailFadeFrames (std::int64_t sampleRate);
/** P: round-half-even (rate x 10 / 1000), in integers: the start of a slice that no fade may touch where /2 is used (GAP-FADE-RULES.md, Review 12). */
std::int64_t sliceFitAttackFrames (std::int64_t sampleRate);
/** The shortest slice that may end in a gap where /2 is used: 25 ms, compared exactly (frames x 1000 >= rate x 25), not rounded (Review 13, ruling 4; rule of use tg.slicefit.use/2). */
inline constexpr std::int64_t sliceFitGapMinimumMs = 25;
constexpr std::int64_t sliceFitGapMinimumFrames (std::int64_t sampleRate) { return (sampleRate * sliceFitGapMinimumMs + 999) / 1000; }
/** The range in which /2 with a gap was measured and passed B5, on generated natural breaks only. A control offers no more than this as tested. */
inline constexpr double sliceFitQualifiedMinRatio = 0.8, sliceFitQualifiedMaxRatio = 1.25;
/** round-half-even (frames x ratio): the position of a slice start, and the output length. */
std::int64_t sliceFitPosition (std::int64_t frames, double ratio);

/** The whole plan, or why not: slices_none, slices_too_many, slices_start, slices_order, slices_outside, slices_ratio,
    slices_too_close, slices_format. */
Result<SliceFitPlan> planSliceFit (const SliceFitRequest& request);

/** The slices whose fade would start inside those first frames, in order. Asked by whoever uses the method, before it renders;
    the method itself does not refuse for it, so its bytes stay what they are. Empty at ratio 1. */
std::vector<std::size_t> sliceFitTouchedAttacks (const SliceFitPlan& plan, std::int64_t sampleRate);

/** The slices that fade out before a gap (slot longer than the slice) and are shorter than sliceFitGapMinimumFrames, in order. Like the function above: a rule for
    using the method, not a part of it. Slices without a fade, slices cut by a shorter slot and ratio 1 are never in it. */
std::vector<std::size_t> sliceFitTooShortForGap (const SliceFitPlan& plan, std::int64_t sampleRate);

/** Renders `in` (planar, every channel plan.frames long) into `out`, which is replaced only when everything went well.
    Errors: planSliceFit's, slices_format, cancelled. `cancelled` may be empty. */
Result<void> applySliceFit (const SliceFitRequest& request, const std::vector<std::vector<double>>& in, std::vector<std::vector<double>>& out,
                            bool (*cancelled) (const void*) = nullptr, const void* context = nullptr);

} // namespace sv::dsp
