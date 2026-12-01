#pragma once
// Multiresolution waveform levels (SV-R32). Signed minimum and maximum per block, per channel, at
// several block sizes. The finest level holds every sample of a short sound and at most 16,384
// blocks of a long one; each coarser level merges four blocks. Display columns are made by taking
// the minimum of the minima and the maximum of the maxima of the blocks a column covers: nothing is
// averaged or smoothed, so a single-sample impulse, a hat's transient, a snare's crack and a kick's
// asymmetric first cycle keep their true height and sign at every width.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace sv::waveform {

/** Recorded with every cached level set; a different version is never used (it is regenerated).
    waveform/2 (final corrective cycle, SV-R39, SV-R40): strict quantisation bounds, non-finite
    samples, a checksummed and fully validated cache format. */
inline constexpr const char* algorithmVersion = "waveform/2";
/** The finest level is halved when it reaches this many blocks, so it ends with 8,192 to 16,383
    blocks: exact (to within a quarter column) at display widths up to 8,192 device pixels. */
inline constexpr std::int64_t baseBlockLimit = 16384;
inline constexpr int levelFactor = 4;
inline constexpr int maxChannels = 8;   // channels beyond the eighth are folded into the eighth

struct Level
{
    std::int64_t blockFrames = 1;
    std::int64_t blocks = 0;
    std::vector<std::int16_t> data;     // block-major, then channel: min, max (value / fullScale * 32767)
};

struct Levels
{
    std::int64_t frames = 0;
    int sampleRate = 0;
    int channels = 0;                   // channels stored (up to maxChannels)
    int sourceChannels = 0;             // channels in the file
    float fullScale = 1.0f;             // largest absolute finite sample value, at least 1 (float files may exceed 1)
    std::int64_t nonFinite = 0;         // NaN or infinite samples in the source (drawn at full scale, never as numbers)
    std::vector<Level> levels;          // [0] finest

    std::size_t bytes() const;
    std::vector<std::uint8_t> encode() const;
    /** SV-R40: decodes a cache entry, or nothing when it is not exactly what encode() writes: wrong
        magic, version or checksum; truncated or extra bytes; counts that do not follow from the frame
        count; a level that does not merge the one below it; a block whose minimum exceeds its
        maximum. Anything decoded is safe to draw (every index the envelope can use is in range). */
    static std::optional<Levels> decode (const std::uint8_t* data, std::size_t size);

    /** True when the finest level holds every sample (block size 1). */
    bool sampleExact() const { return ! levels.empty() && levels[0].blockFrames == 1; }
    /** True when the levels resolve a view with this many frames per column (the finest block is no
        larger than a column). A zoomed view where this is false must read that region of the source
        (planned for the editor); it never draws the finest blocks as if they were detail. */
    bool detailAvailable (double framesPerColumn) const { return ! levels.empty() && (double) levels[0].blockFrames <= std::max (1.0, framesPerColumn); }

    /** The level used for a view with this many frames per column: the coarsest whose block is at
        most a quarter of a column (so a column overreaches by at most a quarter column on each
        side), or the finest when even that is too coarse. */
    const Level& levelFor (double framesPerColumn) const;

    struct Column { float min = 0, max = 0; bool empty = true; };
    /** The signed envelope of frames [start, end) in `columns` equal columns, for one channel
        (channel >= 0) or all channels together (-1). Amplitude units (1.0 = full scale).
        Precision (SV-R39):
        - amplitude: a column's [min, max] contains every sample it covers, exactly (no tolerance),
          and exceeds them by less than one quantisation step (fullScale / 32767) on each side;
        - time: whole blocks of coarser levels are used inside the column and finer levels at its
          edges, so a column includes samples outside its frames only within the finest block at
          each edge (none when the finest level holds every sample: sounds up to 16,384 frames).
        A column with no frames (more columns than frames) is empty. */
    void envelope (std::int64_t start, std::int64_t end, int columns, int channel, std::vector<Column>& out) const;

    /** Sample value (amplitude units) at a frame when sampleExact(), to within half a quantisation
        step; 0 otherwise. */
    float sample (std::int64_t frame, int channel) const;
private:
    void accumulate (std::size_t level, std::int64_t a, std::int64_t b, int c0, int c1, int& lo, int& hi) const;
};

/** Builds levels while the audio is read, in one pass, with memory bounded by baseBlockLimit. */
class LevelBuilder
{
public:
    LevelBuilder (int channels, int sampleRate);
    void add (const float* interleaved, std::int64_t frames);
    Levels finish();
private:
    int channels, stored, rate;
    std::int64_t blockFrames = 1, inBlock = 0, frames = 0;
    std::vector<float> base;            // finished blocks: per channel min, max
    std::vector<float> cur;             // the block being filled
    float absMax = 0;
    std::int64_t nonFinite = 0;
    void closeBlock();
    void halve();
};

} // namespace sv::waveform
