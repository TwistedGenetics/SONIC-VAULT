#pragma once
// Spectral summary vector `fp-summary/0.1-proto`: the C++ port of prototypes/similarity/fingerprint.py
// summary_vector() (Stream E). A DSP feature vector, not an embedding and not a fingerprint: 66 values,
// the mean and the standard deviation over the loud frames of 33 mel-band levels, with the overall gain
// removed, unit length. It decides nothing by itself.
//
// Uses in the integrated app (docs/streams/E-similarity.md, session of 15 December 2026):
// - the candidate source for near duplicates (each new item's nearest neighbours are verified with the
//   fingerprint; RESULTS.md section 1 measured its candidate recall on generated audio only);
// - "Compare by: Spectral" in Find Similar Sounds, stored in feature_vectors (mode 'spectral'). Its
//   musical relevance on real libraries has not been measured: the interface says so.
//
// Pipeline (each step as in the Python reference, with its parameters PHILIPS = FpParams(kind="philips",
// n_fft=1024, fmin=40)):
// 1. Mono mean of the channels, the first round(10 * rate) frames, polyphase resampling to 11,025 Hz at
//    Fraction(11025, rate).limit_denominator(4000) (resamplePoly, the same design as scipy).
// 2. |rfft|^2 of Hann-windowed (numpy.hanning) frames of 1,024 samples, hop 64, centred (512 zeros on each
//    side; a signal shorter than one frame is padded to one frame).
// 3. 33 triangular mel bands (HTK mel, 2595 log10(1 + f / 700)) between 40 Hz and 5 kHz; a band with no
//    weight takes the bin nearest its centre.
// 4. Band levels in dB, floored 60 dB below the loudest cell; frames whose total power is within 30 dB of
//    the loudest frame are "loud".
// 5. v = [mean over loud frames minus its own mean, standard deviation over loud frames (ddof 0)], unit
//    length. Silence (no power at all, or a zero vector) gives no vector.
// Parity with Python and its stated tolerances: tests/streams/similarity/test_spectral_summary.cpp.
#include <cstdint>
#include <vector>

namespace sv::similarity {

struct SpectralSummary
{
    static constexpr const char* method = "fp-summary/0.1-proto";
    static constexpr int bands = 33;
    static constexpr int dimension = 2 * bands;
    static constexpr int analysisRate = 11025;
    static constexpr int nFft = 1024;
    static constexpr int hop = 64;
    static constexpr double fmin = 40.0;
    static constexpr double fmax = 5000.0;
    static constexpr double maxSeconds = 10.0;
    static constexpr double floorRatio = 1e-6;     // 60 dB below the loudest cell
    static constexpr double loudRatio = 1e-3;      // 30 dB below the loudest frame
};

/** The vector (SpectralSummary::dimension values, unit length) of a mono signal in double precision (the
    first round(10 * sampleRate) values are used), or an empty vector for silence. Allocates; never call it
    on the audio thread. */
std::vector<float> spectralSummaryMono (const double* mono, std::int64_t n, int sampleRate);

// ---- building blocks, exposed for the parity tests ---------------------------------------------------
namespace spectral {
/** The 33 x 513 mel filter bank (row-major), as fingerprint._mel_bank(PHILIPS). */
std::vector<double> melBank();
/** Band powers [frames x 33] (row-major) of the analysis signal; frames via `frames`. */
std::vector<double> bandPowers (const std::vector<double>& analysisSignal, int& frames);
} // namespace spectral

} // namespace sv::similarity
