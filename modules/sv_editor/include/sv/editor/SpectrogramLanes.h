#pragma once
// S-6, the editor's Spectrogram tab: the headless part. A spectrogram lane is tg.spectrum/2 (sv/dsp/Spectrum.h)
// computed from PCM (the decoded source, C1, or the processed render; never the overview's levels) over the
// waveform's view, one column per screen column class, on a worker. The lane is laid out on the source
// timeline the waveform shows: for the processed side, source frame s inside the region stands for output
// frame (s - regionStart) / ratio, or (regionEnd - s) / ratio when the recipe reverses; with slices (a break
// fitted to a tempo) each slice for its own place, and what a shorter slot cut away holds the floor; outside the region
// the processed side has nothing and the lane holds the floor there.
#include "sv/dsp/Spectrum.h"
#include "sv/render/Render.h"
#include "sv/render/SliceStage.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sv::editor {

/** What a spectrogram is made from: the original as decoded, or the processed render mapped onto the source
    timeline. */
struct SpectroSide
{
    std::shared_ptr<const render::SourcePcm> pcm;   // the audio analysed
    std::string key;                                // identifies it: "original <pcm hash>" or "processed <recipe hash>"
    bool identity = true;                           // the original: source frame = audio frame
    std::int64_t regionStart = 0, regionEnd = 0;    // processed: the region (source frames)
    double ratio = 1.0;                             // processed: the repitch ratio (output frame = offset / ratio)
    bool reversed = false;                          // processed: the region reversed
    std::vector<render::SlicePlace> slices {};      // processed, fitted by slices: where each lies (then ratio and reversed are not used)
};

/** One lane over a view of the source timeline. */
struct SpectroRequest
{
    double viewStart = 0, viewEnd = 0;   // source frames
    int columns = 0, bands = 0;          // the size class (powers of two, from the view's size)
    int channel = -1;                    // -1: (L + R) / 2 (the Mid lane, or one channel's own), otherwise that channel
    double minHz = 20.0;
};

struct SpectroLane
{
    int columns = 0, bands = 0;
    std::vector<float> db;               // column-major, column 0 at viewStart, band 0 the lowest: db[c * bands + b]
    std::vector<double> bandEdgesHz;     // bands + 1, log-spaced from minHz to the Nyquist frequency
    double viewStart = 0, viewEnd = 0;
    std::int64_t fftsComputed = 0;
};

/** The analysis settings for display (tg.spectrum/2 with fewer frames per column and FFTs up to 8192, so a
    lane costs at most columns x sizes FFTs; narrow low bands are less resolved than the method's default). */
dsp::SpectrumSettings displaySpectrumSettings (const SpectroRequest&);

/** Computes a lane (worker thread). Columns outside the audio (the processed side outside the region) and
    an empty request hold floorDb. */
SpectroLane computeSpectroLane (const SpectroSide&, const SpectroRequest&);

/** The cache key of a lane: the side, the analysis version, the view, the size class and the channel. */
std::string spectroKey (const SpectroSide&, const SpectroRequest&);

/** A size class: the smallest power of two >= n, within [lo, hi]. */
int spectroSizeClass (int n, int lo, int hi);

/** Levels drawn: floorDb and below is the floor colour; topDb (a full-scale sine) is the top colour. */
inline constexpr float spectroFloorDb = -100.0f, spectroTopDb = 0.0f;
/** A level as a position on the colour map, 0 (floor) to 1 (top). */
float spectroUnit (float db);

/** Where a frequency lies on a lane's log axis: 0 at minHz, 1 at maxHz (outside: below 0 or above 1). */
double spectroAxisPosition (double hz, double minHz, double maxHz);

} // namespace sv::editor
