#pragma once
// Zero-crossing search for markers, loop points and slice points (method tg.zero-crossing/1).
//
// A crossing is a boundary between two frames: boundary i (1 <= i < frames) is a crossing when the
// sign changes from frame i-1 to frame i, with 0 counted as positive:
//   rising   x[i-1] < 0 <= x[i]
//   falling  x[i-1] >= 0 > x[i]
// A marker placed on boundary i starts at frame i. Multichannel material is probed on the sum of the
// selected channels (the sign of the sum equals the sign of the mean), or on one channel. A run of
// exact zeros does not cross; silence entered from below crosses (rising) on its first zero.
// Reads planar float PCM (contract C1), never the waveform overview cache.
#include <cstdint>
#include <optional>

namespace sv::dsp {

enum class Slope { any, rising, falling };

struct PlanarView
{
    const float* const* channels = nullptr;
    int numChannels = 0;
    std::int64_t frames = 0;
};

struct ProbeChannels
{
    int channel = -1;            // -1 = the sum of all channels, otherwise that channel
};

/** True when boundary i is a crossing of the requested slope. */
bool isZeroCrossing (const PlanarView&, std::int64_t boundary, Slope, ProbeChannels = {});

/** The crossing nearest to `boundary` within maxDistance boundaries (inclusive), searching both ways;
    on a tie the earlier one. nullopt when there is none. */
std::optional<std::int64_t> nearestZeroCrossing (const PlanarView&, std::int64_t boundary, std::int64_t maxDistance,
                                                 Slope = Slope::any, ProbeChannels = {});

/** The first crossing strictly after (direction > 0) or strictly before (direction < 0) `boundary`,
    within `limit` boundaries. */
std::optional<std::int64_t> nextZeroCrossing (const PlanarView&, std::int64_t boundary, int direction, std::int64_t limit,
                                              Slope = Slope::any, ProbeChannels = {});

} // namespace sv::dsp
