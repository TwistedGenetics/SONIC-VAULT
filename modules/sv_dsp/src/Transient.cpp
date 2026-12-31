#include "sv/dsp/Transient.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>

namespace sv::dsp {

namespace {
constexpr double floorLevel = 0.001;       // -60 dBFS
constexpr double tiny = 0x1p-100;
/** A one-pole step for a time in ms. */
double step (double ms, double sampleRate) { return 1.0 - det::exp (-1000.0 / (ms * sampleRate)); }
/** 0 within 2 dB, 1 from 8 dB. */
double strength (double dB) { return std::min (1.0, std::max (0.0, dB - 2.0) / 6.0); }
double flushed (double v) { return v < tiny ? 0.0 : v; }
/** Not 0 and subnormal as a 32-bit float (rounded to nearest, ties to even): over 2^-150, and under the point from which a double becomes 2^-126. */
bool tinyFloat (double v) { const double a = std::abs (v); return a > 0x1p-150 && a < 0x1.fffffep-127; }
} // namespace

double withoutNewTiny (double source, double result) { return tinyFloat (result) && ! tinyFloat (source) ? 0.0 : result; }

std::int64_t transientLookAhead (double sampleRate) { return (std::int64_t) std::nearbyint (sampleRate / 1000.0); }

TransientGain::TransientGain (double attackDb, double sustainDb, double speed, double sampleRate) : attack (attackDb), sustain (sustainDb)
{
    const double m = det::exp ((0.5 - speed) * 2.0 * det::ln2);     // 4^(0.5 - speed)
    fastRise = step (0.5 * m, sampleRate);
    fastFall = step (50.0 * m, sampleRate);
    slowRise = step (20.0 * m, sampleRate);
    slowFall = step (400.0 * m, sampleRate);
    smooth = step (0.5, sampleRate);
}

double TransientGain::next (double level)
{
    fast += (level > fast ? fastRise : fastFall) * (level - fast);
    rising = fast > rising ? rising + slowRise * (fast - rising) : fast;
    falling = fast > falling ? fast : falling + slowFall * (fast - falling);
    fast = flushed (fast);
    rising = flushed (rising);
    falling = flushed (falling);
    const double f = std::max (fast, floorLevel), u = std::max (rising, floorLevel), d = std::max (falling, floorLevel);
    const double up = strength (det::gainToDb (f / u));
    const double down = strength (det::gainToDb (d / f)) * std::min (1.0, det::gainToDb (f / floorLevel) / 12.0);     // fades out in the last 12 dB above the floor
    const double wanted = std::clamp (attack * up + sustain * down, -transientMaxDb, transientMaxDb);
    gain += smooth * (wanted - gain);
    if (wanted == 0 && std::abs (gain) < 1e-6) gain = 0;
    return gain;
}

void applyTransient (std::vector<std::vector<double>>& channels, double attackDb, double sustainDb, double speed, double sampleRate)
{
    if ((attackDb == 0 && sustainDb == 0) || channels.empty()) return;
    const std::size_t frames = channels[0].size(), ahead = (std::size_t) transientLookAhead (sampleRate);
    TransientGain follow (attackDb, sustainDb, speed, sampleRate);
    for (std::size_t n = 0; n < frames + ahead; ++n)
    {
        double level = 0;                                            // after the end the detector hears silence
        if (n < frames) for (const auto& c : channels) level = std::max (level, std::abs (c[n]));
        const double g = follow.next (level);
        if (n < ahead || g == 0) continue;
        const double by = det::dbToGain (g);
        for (auto& c : channels) c[n - ahead] = withoutNewTiny (c[n - ahead], c[n - ahead] * by);              // frames up to n - ahead are not read again
    }
}

} // namespace sv::dsp
