#pragma once
// Internal to sv_similarity: reads the mono mix-down (mean of the channels) of the first frames of a
// contract C1 source, in blocks. Shared by PitchInvariant.cpp and PitchVariant.cpp. Not a public header.
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sv::similarity::detail {

struct MonoPrefix
{
    std::vector<double> mono;   // the first min(frames, round(maxSeconds * rate)) frames
    int sampleRate = 0;
    std::int64_t totalFrames = 0;
};

/** Errors: the source's own (passed through); invalid_pcm (no channels, or a rate that is not a positive
    whole number); too_short (no frames); read_error (fewer frames than info() states). */
inline Result<MonoPrefix> readMonoPrefix (const contracts::PcmSource& source, double maxSeconds, std::int64_t blockFrames)
{
    const auto& info = source.info();
    const double rate = info.sampleRate;
    if (info.channels < 1 || ! (rate > 0.0) || rate != std::floor (rate) || rate > 1.0e7)
        return Error { "invalid_pcm", "the source has no channels or a sample rate that is not a positive whole number" };
    if (info.frames <= 0)
        return Error { "too_short", "the source has no frames" };
    MonoPrefix out;
    out.sampleRate = (int) rate;
    out.totalFrames = info.frames;
    const auto want = std::min<std::int64_t> (info.frames, std::llround (maxSeconds * rate));
    const auto channels = (std::size_t) info.channels;
    out.mono.assign ((std::size_t) want, 0.0);
    const auto block = (std::size_t) std::min<std::int64_t> (blockFrames, want);
    std::vector<std::vector<float>> planar (channels, std::vector<float> (block));
    std::vector<float*> ptrs (channels);
    for (std::size_t c = 0; c < channels; ++c)
        ptrs[c] = planar[c].data();
    std::int64_t done = 0;
    while (done < want)
    {
        const auto count = std::min<std::int64_t> ((std::int64_t) block, want - done);
        auto got = source.read (done, count, ptrs.data());
        if (! got)
            return got.error();
        const auto n = *got;
        if (n <= 0)
            return Error { contracts::pcmErrorRead, "the source returned fewer frames than its info() states" };
        for (std::int64_t k = 0; k < n; ++k)
        {
            double s = (double) planar[0][(std::size_t) k];
            for (std::size_t c = 1; c < channels; ++c)
                s += (double) planar[c][(std::size_t) k];
            out.mono[(std::size_t) (done + k)] = channels == 1 ? s : s / (double) channels;
        }
        done += n;
    }
    return out;
}

} // namespace sv::similarity::detail
