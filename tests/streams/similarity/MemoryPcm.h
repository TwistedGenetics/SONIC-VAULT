#pragma once
// A contract C1 source over interleaved float32 frames held in memory (tests and the bench only), with
// optional fault injection. Follows C1: read() returns min(count, frames - start) frames, planar.
#include "sv/contracts/PcmAccess.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace svtest {

class MemoryPcmSource final : public sv::contracts::PcmSource
{
public:
    MemoryPcmSource (std::vector<float> interleaved, int channels, double sampleRate, std::string pcmHash = "xxh3-128:00000000000000000000000000000000")
        : data (std::move (interleaved))
    {
        meta.channels = channels;
        meta.sampleRate = sampleRate;
        meta.frames = channels > 0 ? (std::int64_t) (data.size() / (std::size_t) channels) : 0;
        meta.pcmHash = std::move (pcmHash);
    }
    const sv::contracts::PcmInfo& info() const override { return meta; }
    sv::Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override
    {
        if (failWith)
            return sv::Error { *failWith, "injected" };
        if (start < 0 || count < 0 || start > meta.frames)
            return sv::Error { sv::contracts::pcmErrorReadRange, "out of range" };
        std::int64_t n = std::min (count, meta.frames - start);
        if (shortAfter >= 0 && start >= shortAfter)
            n = 0;                                            // misbehaving source: ends early
        for (std::int64_t k = 0; k < n; ++k)
            for (int c = 0; c < meta.channels; ++c)
                channels[c][k] = data[(std::size_t) (start + k) * (std::size_t) meta.channels + (std::size_t) c];
        furthest = std::max (furthest.load(), start + n);
        ++reads;
        return n;
    }

    std::optional<std::string> failWith;     // every read fails with this code
    std::int64_t shortAfter = -1;            // reads from this frame on return 0 frames
    mutable std::atomic<std::int64_t> furthest { 0 };
    mutable std::atomic<int> reads { 0 };

private:
    std::vector<float> data;
    sv::contracts::PcmInfo meta;
};

} // namespace svtest
