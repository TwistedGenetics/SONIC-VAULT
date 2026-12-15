#pragma once
// The vintage sampler's "hardware-inspired" styles, method tg.vintage/1 (docs/research/editor/
// DSP-SPECIFICATIONS.md §12; F-10, D-41): drive, an optional anti-alias filter, sample and hold at the
// style's rate, the style's word length, an optional output filter, then the dry/wet mix. A character
// stage (§8): the held samples, quantisation and aliasing are intended. The styles take the machines'
// published nominal word length and rate; nothing here claims to emulate any machine.
#include <optional>
#include <string>
#include <vector>

namespace sv::dsp {

inline constexpr const char* vintageMethod = "tg.vintage/1";

struct VintageStyle
{
    std::string name;            // "SP-1200 style"
    int bits = 16;               // word length b
    long long rate = 44100;      // fm, Hz (an integer)
    bool antiAlias = false;      // 4th-order Butterworth low-pass at 0.45 fm before the hold
    bool outputFilter = false;   // the same after the quantiser
};

/** The style for a recipe machine name ("sp1200", "mpc60", "s1000"); nullopt for a style tg.vintage/1
    does not define (s950, amiga: variable rates, no rate in the recipe). */
std::optional<VintageStyle> vintageStyle (const std::string& machine);
/** Why a machine has no style (empty when it has one). */
std::string vintageRefusal (const std::string& machine);

/** The two Butterworth sections' Q values (1 / (2 cos(pi/8)), 1 / (2 cos(3 pi/8))). */
inline constexpr double butterworthQ1 = 0.5411961001461970, butterworthQ2 = 1.3065629648763764;

/** Steps 1 to 6 of §12 on one channel at render rate fs, in place: drive (0..1), mix (0..1). */
void applyVintage (std::vector<double>& x, double fs, const VintageStyle& style, double drive, double mix);

/** Step 1 alone: tanh(g x) / tanh(g) with g = 4 drive (x unchanged when drive is 0). */
double vintageDrive (double x, double drive);

} // namespace sv::dsp
