#pragma once
// Near-duplicate fingerprint `fingerprint/0.1-proto` (spectral fine-structure signs): the C++ port of
// prototypes/similarity/fingerprint.py (kind "fine"). Parity with the Python reference is tested on
// fixed signals (tests/streams/similarity/test_fingerprint.cpp); the tolerances are stated there.
//
// Pipeline: mono mix-down, the first max_seconds, polyphase resampling to 11025 Hz (the same filter
// design and alignment as scipy.signal.resample_poly), Hann 512 / hop 64 centred frames, linear bins
// 43 Hz - 5 kHz, level in dB relative to the loudest cell clamped at -50 dB, fine structure = level minus
// its +/-3-bin moving average; one sign bit per cell and a mask bit for cells within 35 dB of the
// loudest cell. Matching: bit agreement over cells unmasked in both, maximised over every time offset.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sv::similarity {

struct FpParams
{
    int sampleRate = 11025;
    int nFft = 512;
    int hop = 64;
    double fmin = 43.0;
    double fmax = 5000.0;
    double maxSeconds = 10.0;
    double clampDb = 50.0;
    double maskDb = 35.0;
    int smoothBins = 3;
    bool operator== (const FpParams&) const = default;
    static constexpr const char* method = "fingerprint/0.1-proto";
};

struct Fingerprint
{
    FpParams params;
    int rows = 0;                         // frequency bins
    int frames = 0;
    int wordsPerFrame = 0;                // ceil(rows / 64)
    std::vector<std::uint64_t> sign;      // frames x wordsPerFrame, bit r of frame f = sign of row r
    std::vector<std::uint64_t> mask;
    double durationSeconds = 0.0;

    bool signAt (int row, int frame) const { return (sign[(std::size_t) frame * wordsPerFrame + (std::size_t) (row >> 6)] >> (row & 63)) & 1u; }
    bool maskAt (int row, int frame) const { return (mask[(std::size_t) frame * wordsPerFrame + (std::size_t) (row >> 6)] >> (row & 63)) & 1u; }
    std::int64_t maskedCells() const;
    /** Stored size without compression: one sign bit and one mask bit per cell (as the Python reference). */
    std::size_t packedBytes() const { return 2 * (((std::size_t) rows * (std::size_t) frames + 7) / 8); }
};

struct FingerprintMatch
{
    double score = 0.0;                   // agreeing cells / jointly unmasked cells at the best offset; 0 if not comparable
    int offsetFrames = 0;                 // frame j of a lines up with frame j - offset of b
    std::int64_t overlapCells = 0;
    bool comparable = false;
};

/** Builds a fingerprint from interleaved float blocks as they are decoded (no second decode). Keeps the
    mono mix-down of the first maxSeconds; the work happens in finish(). */
class FingerprintBuilder
{
public:
    FingerprintBuilder (double sampleRate, int channels, FpParams params = {});
    void add (const float* interleaved, std::int64_t frames);
    Fingerprint finish();
private:
    double rate;
    int channels;
    FpParams p;
    std::int64_t limit;
    std::int64_t seen = 0;
    std::vector<double> mono;
};

Fingerprint fingerprint (const float* interleaved, std::int64_t frames, int channels, double sampleRate, const FpParams& params = {});
/** The same from a mono signal in double precision (as the Python reference's float64 arrays); the first
    maxSeconds are used, and the duration is min(n / sampleRate, maxSeconds). */
Fingerprint fingerprintMono (const double* mono, std::int64_t n, double sampleRate, const FpParams& params = {});

/** Throws std::invalid_argument if the two were made with different parameters (never compared). */
FingerprintMatch compare (const Fingerprint& a, const Fingerprint& b, double minCoverSmall = 0.5, double minCoverLarge = 0.25,
                          std::int64_t minCells = 64);

// ---- building blocks (exposed for parity tests) ------------------------------------------------------

/** Python's Fraction(num, den).limit_denominator(maxDen), as (numerator, denominator). */
std::pair<std::int64_t, std::int64_t> limitDenominator (std::int64_t num, std::int64_t den, std::int64_t maxDen);
/** Python's Fraction(x).limit_denominator(maxDen) for a finite double 2^-8 <= x <= 2^8 (Fraction(x) is the
    exact binary value of x); throws std::invalid_argument outside that range. */
std::pair<std::int64_t, std::int64_t> limitDenominatorReal (double x, std::int64_t maxDen);
/** scipy.signal.resample_poly(x, up, down) with its default Kaiser (beta 5) window and zero padding. */
std::vector<double> resamplePoly (const std::vector<double>& x, std::int64_t up, std::int64_t down);

} // namespace sv::similarity
