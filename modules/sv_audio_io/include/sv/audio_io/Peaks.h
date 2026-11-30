#pragma once
// Overview peaks for browser waveforms (ADR-0008): min/max per column, folded across channels,
// quantised to int8. Built while decoding, so waveforms never require decoding on the UI thread.
#include <cstdint>
#include <vector>

namespace sv::audio {

struct OverviewPeaks
{
    static constexpr int version = 1;
    std::vector<std::int8_t> minv, maxv;     // same length = number of columns
    int columns() const { return (int) maxv.size(); }
    std::vector<std::uint8_t> encode() const;              // [version][u16 columns][min...][max...]
    static OverviewPeaks decode (const std::uint8_t* data, std::size_t size);
};

class PeakBuilder
{
public:
    explicit PeakBuilder (int channels, int framesPerChunk = 256);
    void add (const float* interleaved, std::int64_t frames);
    OverviewPeaks finish (int columns = 1024) const;
private:
    int channels, chunk;
    std::int64_t inChunk = 0;
    float curMin = 0, curMax = 0;
    std::vector<float> mins, maxs;
};

} // namespace sv::audio
