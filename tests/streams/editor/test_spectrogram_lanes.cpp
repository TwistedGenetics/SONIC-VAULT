// S-6, the editor's Spectrogram tab: the lanes it draws (sv/editor/SpectrogramLanes.h), against analytic
// expectations. A sine lands in the band that holds its frequency, in every column; an exponential chirp follows
// its line column by column; silence is the floor everywhere; each lane reads its own channel, and the Mid lane
// (L + R) / 2; the processed side is laid out on the source timeline (outside the region: the floor; reversed:
// mirrored; repitched: the frequency times the ratio).
#include "sv/editor/SpectrogramLanes.h"
#include "sv/recipe/RecipeIO.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace sv::editor;

namespace {

constexpr double pi = 3.141592653589793;

std::shared_ptr<sv::render::SourcePcm> pcmOf (int rate, std::vector<std::vector<float>> channels)
{
    auto p = std::make_shared<sv::render::SourcePcm>();
    p->sampleRate = rate;
    p->channels = std::move (channels);
    return p;
}

std::vector<float> sine (double hz, double amplitude, int rate, std::int64_t frames)
{
    std::vector<float> x ((std::size_t) frames);
    for (std::int64_t n = 0; n < frames; ++n) x[(std::size_t) n] = (float) (amplitude * std::sin (2 * pi * hz * (double) n / rate));
    return x;
}

/** f(t) = f0 (f1 / f0)^(t / T): its phase is the integral of 2 pi f. */
std::vector<float> chirp (double f0, double f1, int rate, std::int64_t frames)
{
    std::vector<float> x ((std::size_t) frames);
    const double T = (double) frames / rate, k = std::log (f1 / f0) / T;
    for (std::int64_t n = 0; n < frames; ++n)
    {
        const double t = (double) n / rate;
        x[(std::size_t) n] = (float) (0.5 * std::sin (2 * pi * f0 * (std::exp (k * t) - 1) / k));
    }
    return x;
}

double chirpHz (double f0, double f1, double t, double T) { return f0 * std::pow (f1 / f0, t / T); }

int bandOf (const SpectroLane& l, double hz)
{
    for (int b = 0; b < l.bands; ++b) if (hz >= l.bandEdgesHz[(std::size_t) b] && hz < l.bandEdgesHz[(std::size_t) b + 1]) return b;
    return -1;
}

int peakBand (const SpectroLane& l, int c)
{
    const auto* col = &l.db[(std::size_t) c * (std::size_t) l.bands];
    return (int) (std::max_element (col, col + l.bands) - col);
}

SpectroSide original (std::shared_ptr<sv::render::SourcePcm> p) { SpectroSide s; s.pcm = std::move (p); s.key = "original test"; return s; }

SpectroRequest request (double from, double to, int columns, int bands, int channel = -1)
{
    SpectroRequest r;
    r.viewStart = from;
    r.viewEnd = to;
    r.columns = columns;
    r.bands = bands;
    r.channel = channel;
    return r;
}

} // namespace

TEST_CASE ("spectrogram lanes: a sine lands in the band holding its frequency in every column, and on its row of the axis", "[editor][spectrogram]")
{
    const int rate = 44100;
    for (double hz : { 110.0, 1000.0, 6000.0 })
    {
        const auto lane = computeSpectroLane (original (pcmOf (rate, { sine (hz, 0.5, rate, rate * 2) })), request (0, rate * 2, 128, 128));
        REQUIRE ((lane.columns == 128 && lane.bands == 128 && lane.bandEdgesHz.size() == 129));
        const int want = bandOf (lane, hz);
        REQUIRE (want >= 0);
        int hits = 0;
        for (int c = 2; c < 126; ++c) hits += std::abs (peakBand (lane, c) - want) <= 1;   // away from the edges, where the window runs off the audio
        INFO (hz << " Hz: band " << want << " (" << lane.bandEdgesHz[(std::size_t) want] << " - " << lane.bandEdgesHz[(std::size_t) want + 1] << " Hz)");
        CHECK (hits == 124);
        // a 0.5 amplitude sine reads -6.02 dB summed over the bands its main lobe covers (tg.spectrum/2), within 0.5 dB
        double power = 0;
        for (int b = std::max (0, want - 3); b <= std::min (lane.bands - 1, want + 3); ++b) power += std::pow (10.0, lane.db[64 * 128 + (std::size_t) b] / 10.0);
        CHECK (std::abs (10 * std::log10 (power) - 20 * std::log10 (0.5)) <= 0.5);
        // the row: the band's position on the log axis is where the frequency is, within one band
        const double pos = spectroAxisPosition (hz, 20.0, rate / 2.0);
        CHECK (std::abs (pos * lane.bands - (want + 0.5)) <= 1.0);
    }
}

TEST_CASE ("spectrogram lanes: an exponential chirp follows its line column by column", "[editor][spectrogram]")
{
    const int rate = 48000;
    const std::int64_t frames = rate * 4;
    const double f0 = 100, f1 = 12000, T = (double) frames / rate;
    const auto lane = computeSpectroLane (original (pcmOf (rate, { chirp (f0, f1, rate, frames) })), request (0, (double) frames, 256, 128));
    int within = 0, counted = 0;
    for (int c = 4; c < 252; ++c)
    {
        const double t = (c + 0.5) * T / 256;   // the column's centre
        const int want = bandOf (lane, chirpHz (f0, f1, t, T));
        within += std::abs (peakBand (lane, c) - want) <= 1;
        ++counted;
    }
    INFO (within << " of " << counted << " columns within one band of the chirp's frequency at their centre");
    CHECK (within == counted);
    // zoomed in on one second in the middle: the same line, at the view's own columns
    const auto zoom = computeSpectroLane (original (pcmOf (rate, { chirp (f0, f1, rate, frames) })), request (rate * 1.5, rate * 2.5, 128, 128));
    int zoomWithin = 0;
    for (int c = 2; c < 126; ++c) zoomWithin += std::abs (peakBand (zoom, c) - bandOf (zoom, chirpHz (f0, f1, 1.5 + (c + 0.5) / 128.0, T))) <= 1;
    CHECK (zoomWithin == 124);
}

TEST_CASE ("spectrogram lanes: silence is the floor everywhere; the floor and top of the colour map", "[editor][spectrogram]")
{
    const int rate = 44100;
    const auto lane = computeSpectroLane (original (pcmOf (rate, { std::vector<float> ((std::size_t) rate, 0.0f) })), request (0, rate, 64, 64));
    CHECK (std::all_of (lane.db.begin(), lane.db.end(), [] (float d) { return d <= spectroFloorDb; }));
    CHECK (std::all_of (lane.db.begin(), lane.db.end(), [] (float d) { return spectroUnit (d) == 0.0f; }));
    CHECK (spectroUnit (spectroFloorDb) == 0.0f);
    CHECK (spectroUnit (spectroTopDb) == 1.0f);
    CHECK (spectroUnit (-50.0f) == 0.5f);
    CHECK (spectroUnit (6.0f) == 1.0f);
    // an empty view, or no audio: the floor, nothing computed
    const auto none = computeSpectroLane (SpectroSide {}, request (0, rate, 16, 16));
    CHECK ((none.db.size() == 256 && none.fftsComputed == 0));
    CHECK (std::all_of (none.db.begin(), none.db.end(), [] (float d) { return d <= spectroFloorDb; }));
}

TEST_CASE ("spectrogram lanes: each lane reads its channel; the Mid lane reads (L + R) / 2", "[editor][spectrogram]")
{
    const int rate = 44100;
    const auto stereo = pcmOf (rate, { sine (440, 0.5, rate, rate), sine (3000, 0.5, rate, rate) });
    const auto left = computeSpectroLane (original (stereo), request (0, rate, 32, 128, 0));
    const auto right = computeSpectroLane (original (stereo), request (0, rate, 32, 128, 1));
    const auto mid = computeSpectroLane (original (stereo), request (0, rate, 32, 128, -1));
    const int b440 = bandOf (left, 440), b3k = bandOf (left, 3000);
    CHECK (peakBand (left, 16) == b440);
    CHECK (peakBand (right, 16) == b3k);
    // L alone holds nothing at 3 kHz (below -100 dB, the floor), R nothing at 440 Hz
    CHECK (left.db[16 * 128 + (std::size_t) b3k] < -100.0f);
    CHECK (right.db[16 * 128 + (std::size_t) b440] < -100.0f);
    // Mid: both tones, each at half its amplitude (-6.02 dB below the channel's own), within 0.1 dB
    const float l440 = left.db[16 * 128 + (std::size_t) b440], m440 = mid.db[16 * 128 + (std::size_t) b440];
    const float r3k = right.db[16 * 128 + (std::size_t) b3k], m3k = mid.db[16 * 128 + (std::size_t) b3k];
    CHECK (std::abs ((l440 - m440) - 6.0206f) <= 0.1f);
    CHECK (std::abs ((r3k - m3k) - 6.0206f) <= 0.1f);
    // a mono source: channel 0, and the mean of its one channel, are the same lane
    const auto mono = pcmOf (rate, { sine (440, 0.5, rate, rate) });
    CHECK (computeSpectroLane (original (mono), request (0, rate, 16, 64, 0)).db == computeSpectroLane (original (mono), request (0, rate, 16, 64, -1)).db);
    // a channel the audio does not have reads the mean (a mono render under a stereo lane setting)
    CHECK (computeSpectroLane (original (mono), request (0, rate, 16, 64, 1)).db == computeSpectroLane (original (mono), request (0, rate, 16, 64, 0)).db);
}

TEST_CASE ("spectrogram lanes: the processed side on the source timeline (region, reversed, repitched)", "[editor][spectrogram]")
{
    const int rate = 44100;
    const std::int64_t frames = rate * 4;
    const double f0 = 200, f1 = 3200, T = (double) frames / rate;
    const auto src = pcmOf (rate, { chirp (f0, f1, rate, frames) });
    // the processed audio as the renderer makes it: region 1 s to 3 s, reversed, up an octave (ratio 2)
    auto r = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", sv::render::pcmHash (*src), rate, 1, frames });
    r.region.startFrame = rate;
    r.region.endFrame = rate * 3;
    r.region.reverse = true;
    r.pitch.transposeSemitones = 12;
    const auto rendered = sv::render::renderAudio (*src, r);
    REQUIRE (rendered.ok());
    auto out = pcmOf (rate, {});
    out->channels.emplace_back (rendered->channels[0].begin(), rendered->channels[0].end());
    REQUIRE (out->frames() == rate);   // two seconds at twice the speed
    SpectroSide side;
    side.pcm = out;
    side.key = "processed test";
    side.identity = false;
    side.regionStart = rate;
    side.regionEnd = rate * 3;
    side.ratio = sv::render::pitchRatio (r);
    side.reversed = true;
    const auto lane = computeSpectroLane (side, request (0, (double) frames, 256, 128));
    // outside the region (source 0 - 1 s and 3 - 4 s: columns 0 - 63 and 192 - 255) the floor
    bool floor = true;
    for (int c : { 0, 30, 62, 193, 220, 255 })
        for (int b = 0; b < lane.bands; ++b) floor = floor && lane.db[(std::size_t) c * 128 + (std::size_t) b] <= spectroFloorDb;
    CHECK (floor);
    // inside, at source time t the processed audio holds the source's frequency at t, an octave up: the line is
    // where the waveform shows that moment, mirrored back by the reverse
    int within = 0, counted = 0;
    for (int c = 68; c < 188; ++c)
    {
        const double t = (c + 0.5) * T / 256;
        within += std::abs (peakBand (lane, c) - bandOf (lane, 2 * chirpHz (f0, f1, t, T))) <= 1;
        ++counted;
    }
    INFO (within << " of " << counted);
    CHECK (within == counted);
}

TEST_CASE ("spectrogram lanes: keys, size classes and the work a lane costs", "[editor][spectrogram]")
{
    SpectroSide a = original (nullptr), b = original (nullptr);
    b.key = "processed x";
    const auto r = request (0, 1000, 512, 128);
    auto r2 = r;
    r2.viewEnd = 2000;
    auto r3 = r;
    r3.channel = 1;
    CHECK (spectroKey (a, r) == spectroKey (a, r));
    CHECK (spectroKey (a, r) != spectroKey (b, r));
    CHECK (spectroKey (a, r) != spectroKey (a, r2));
    CHECK (spectroKey (a, r) != spectroKey (a, r3));
    CHECK (spectroKey (a, r).find (sv::dsp::spectrumMethodVersion) != std::string::npos);
    CHECK (spectroSizeClass (950, 64, 2048) == 1024);
    CHECK (spectroSizeClass (1024, 64, 2048) == 1024);
    CHECK (spectroSizeClass (10, 64, 2048) == 64);
    CHECK (spectroSizeClass (5000, 64, 2048) == 2048);
    // a typical lane: a 5.6 s stereo break at 44.1 kHz, the whole file at 1024 columns and 128 bands
    const int rate = 44100;
    const std::int64_t frames = 249035;
    const auto p = pcmOf (rate, { chirp (100, 8000, rate, frames), chirp (150, 9000, rate, frames) });
    const auto t0 = std::chrono::steady_clock::now();
    const auto lane = computeSpectroLane (original (p), request (0, (double) frames, 1024, 128, 0));
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    WARN ("a 1024 x 128 lane of 249,035 frames: " << lane.fftsComputed << " FFTs, " << ms << " ms (this machine, this build)");
    const auto s = displaySpectrumSettings (request (0, 1, 1024, 128));
    CHECK (lane.fftsComputed <= (std::int64_t) 1024 * s.maxFramesPerColumn * 3);   // sizes 2048, 4096, 8192
}
