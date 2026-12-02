#pragma once
// Spectrogram and spectrum data for the editor's display, method tg.spectrum/1. Read from PCM.
// Deterministic on every platform (DetMath twiddles, window and logarithm; fixed order of
// operations) and bounded in memory: the result is columns x bands values whatever the length, and
// at most maxFramesPerColumn FFTs are taken per column.
//
// Frame: Hann window of fftSize frames centred on its time; the signal is zero outside the range.
// Band level in dB: 10 log10(4 / (N * sum(w^2)) * sum of |X[k]|^2 over the bins whose centre lies in
// the band), so a full-scale sine reads 0 dB in the band holding it. A band narrower than the bin
// spacing takes the bin nearest its centre. Bands are log-spaced from minHz to the Nyquist frequency.
// A column of the spectrogram covers frames [start + floor(c * len / columns), ... next column) and
// holds, per band, the largest level among up to maxFramesPerColumn evenly spaced frames in it (so
// short hits stay visible when zoomed out). The spectrum is the mean power over up to maxFrames
// evenly spaced frames in the range (Welch-style). Levels are floored at -200 dB.
#include "sv/dsp/ZeroCrossing.h"
#include <cstdint>
#include <vector>

namespace sv::dsp {

inline constexpr const char* spectrumMethodVersion = "tg.spectrum/1";

struct SpectrumSettings
{
    int fftSize = 2048;              // power of two, 64 .. 32768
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
};

Spectrogram spectrogram (const PlanarView& pcm, double sampleRate, std::int64_t start, std::int64_t end, int columns,
                         const SpectrumSettings& = {});

/** Mean spectrum of [start, end): one dB value per band. */
std::vector<float> spectrum (const PlanarView& pcm, double sampleRate, std::int64_t start, std::int64_t end,
                             const SpectrumSettings& = {}, std::vector<double>* bandEdgesHz = nullptr);

} // namespace sv::dsp
