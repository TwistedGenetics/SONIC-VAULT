#pragma once
// The transient shaper, method tg.transient/1 (docs/research/editor/SPEC-TRANSIENT-1.md): one fast follower of the level is compared with one that
// rises slowly (the attack) and one that falls slowly (the decay). One gain for all channels, at most 12 dB either way, no threshold down to
// -60 dBFS, 1 ms of look-ahead that the offline render takes from the sound itself (no latency). Double precision, elementary functions from DetMath.
// It never limits or clips, and never makes a number too small for a normal 32-bit float out of one that was not (addendum 2).
// Quiet material up to 1 ms before a loud hit, and after it until the followers have fallen, is changed with the hit.
#include <cstdint>
#include <vector>

namespace sv::dsp {

inline constexpr const char* transientMethod = "tg.transient/1";
inline constexpr double transientMaxDb = 12;       // the caller refuses |attack| and |sustain| above it

/** What the shaper gives for a value `source` that its gain has made `result` (SPEC-TRANSIENT-1, addendum 3): 0 when the result is, as a 32-bit float, not 0 and
    under the smallest normal one while the source was not; otherwise the result. Compares doubles only, so FTZ, DAZ and FZ change nothing in it. */
double withoutNewTiny (double source, double result);

/** Frames of look-ahead: 1 ms, rounded half to even. */
std::int64_t transientLookAhead (double sampleRate);

/** The recursion of section 3: the level of a frame (the largest magnitude of its channels) in, the gain in dB for the frame look-ahead before it out. */
class TransientGain
{
public:
    TransientGain (double attackDb, double sustainDb, double speed, double sampleRate);
    double next (double level);
private:
    double attack, sustain, fastRise, fastFall, slowRise, slowFall, smooth;
    double fast = 0, rising = 0, falling = 0, gain = 0;
};

/** All channels (of one length) in place. attack = sustain = 0 changes nothing, not even the sign of a zero. */
void applyTransient (std::vector<std::vector<double>>& channels, double attackDb, double sustainDb, double speed, double sampleRate);

} // namespace sv::dsp
