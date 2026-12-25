#pragma once
// Spectrogram and spectrum data for the editor's display, method tg.spectrum/2. Read from PCM.
// Deterministic on every platform (DetMath twiddles, window and logarithm; fixed order of operations)
// and bounded: the result is columns x bands values whatever the length.
//
// Bands are log-spaced from minHz to the Nyquist frequency. Each band is analysed with the smallest
// power-of-two FFT size N >= fftSize at which it spans minBinsPerBand bins, up to maxFftSize (so low,
// narrow bands get the frequency resolution they need; their time resolution is coarser, as in any
// multi-resolution analysis). Frame: Hann window of N frames centred on its time; zero outside the range.
// Band power: each bin k stands for [(k - 1/2), (k + 1/2)) x fs/N and gives its power |X[k]|^2 to the
// bands it overlaps in proportion to the overlap, so no bin is counted twice and the bands of one size
// add up to its whole spectrum. Level in dB: 10 log10(4 / (N * sum(w^2)) * that power), so a full-scale
// sine reads 0 dB summed over the bands its main lobe covers (one band when the band spans at least
// minBinsPerBand bins). Levels are floored at -200 dB.
// Spectrogram: column c covers frames [start + floor(c * len / columns), ... next column) and holds,
// per band, the largest level among that size's frames in it: up to maxFramesPerColumn, about one per
// quarter window. Spectrum: per band, the mean power over up to maxFrames frames of its size, about
// one per half window (Welch-style). Work per spectrogram column is at most maxFramesPerColumn FFTs
// per size used (at most 10 sizes, 64 .. 32768).
// tg.spectrum/1 (third increment) used one size and gave a band narrower than a bin its nearest bin,
// which counted low bins in several bands (a full-scale 60 Hz tone read -2.85 dB at fftSize 4096).
#include "sv/dsp/ZeroCrossing.h"
#include <cstdint>
#include <vector>

namespace sv::dsp {

inline constexpr const char* spectrumMethodVersion = "tg.spectrum/2";

struct SpectrumSettings
{
    int fftSize = 2048;              // base size: power of two, 64 .. 32768
    int maxFftSize = 32768;          // largest size for narrow bands (>= fftSize, <= 32768)
    double minBinsPerBand = 4.0;     // a Hann main lobe is 4 bins wide
    int bands = 96;
    double minHz = 20.0;
    int maxFramesPerColumn = 8;      // spectrogram
    int maxFrames = 64;              // spectrum
    int channel = -1;                // -1 = mean of the channels, otherwise that channel
};

struct Spectrogram
{
    int columns = 0, bands = 0;
    std::vector<float> db;           // column-major: db[c * bands + b]
    std::vector<double> bandEdgesHz; // bands + 1 edges
    std::int64_t fftsComputed = 0;
    int fftSizesUsed = 0;
};

Spectrogram spectrogram (const PlanarView& pcm, double sampleRate, std::int64_t start, std::int64_t end, int columns,
                         const SpectrumSettings& = {});

/** Mean spectrum of [start, end): one dB value per band. */
std::vector<float> spectrum (const PlanarView& pcm, double sampleRate, std::int64_t start, std::int64_t end,
                             const SpectrumSettings& = {}, std::vector<double>* bandEdgesHz = nullptr);

} // namespace sv::dsp
