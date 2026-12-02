// Command-line runner of the C++ DSP ports for the Python parity harness (prototypes/ai-dsp/port_parity.py).
// Stream D. Reads raw little-endian float32 mono and prints one JSON object. Tests and tools only.
//   sv_ai_dsp_cli tempo  <file.f32> <sample rate>
//   sv_ai_dsp_cli key    <file.f32> <sample rate>
//   sv_ai_dsp_cli octave <file.f32> <sample rate> <f0 Hz>
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_Tempo.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

using namespace sv::analysis::ml;

static std::string num (double v)
{
    if (std::isnan (v)) return "{\"status\": \"nan\"}";
    if (std::isinf (v)) return v > 0 ? "{\"status\": \"+inf\"}" : "{\"status\": \"-inf\"}";
    char b[64];
    std::snprintf (b, sizeof b, "%.17g", v);
    return b;
}
static std::string opt (const std::optional<double>& v) { return v ? num (*v) : "null"; }
static std::string str (const std::string& s) { return "\"" + s + "\""; }

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage: %s tempo|key|octave file.f32 rate [f0]\n", argv[0]); return 2; }
    const std::string mode = argv[1];
    std::ifstream in (argv[2], std::ios::binary);
    if (! in) { std::fprintf (stderr, "cannot read %s\n", argv[2]); return 2; }
    std::vector<char> bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    std::vector<float> x (bytes.size() / sizeof (float));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        unsigned char b[4] = { (unsigned char) bytes[4 * i], (unsigned char) bytes[4 * i + 1], (unsigned char) bytes[4 * i + 2], (unsigned char) bytes[4 * i + 3] };
        std::uint32_t u = (std::uint32_t) b[0] | ((std::uint32_t) b[1] << 8) | ((std::uint32_t) b[2] << 16) | ((std::uint32_t) b[3] << 24);
        static_assert (sizeof (float) == 4);
        float f;
        std::memcpy (&f, &u, 4);
        x[i] = f;
    }
    const double rate = std::atof (argv[3]);
    const auto n = (std::int64_t) x.size();
    if (mode == "tempo")
    {
        const auto r = estimateTempo (x.data(), n, rate);
        std::string c = "[";
        for (std::size_t i = 0; i < r.candidates.size(); ++i)
            c += (i ? ", [" : "[") + num (r.candidates[i].bpm) + ", " + opt (r.candidates[i].salience) + "]";
        c += "]";
        std::printf ("{\"method\": %s, \"gate\": %s, \"bpm\": %s, \"score\": %s, \"family_score\": %s, \"snapped\": %s, "
                     "\"loop_beats\": %d, \"unsnapped_bpm\": %s, \"seam_correlation\": %s, \"onsets\": %d, \"candidates\": %s}\n",
                     str (r.method).c_str(), str (r.gate).c_str(), opt (r.bpm).c_str(), opt (r.score).c_str(), opt (r.familyScore).c_str(),
                     r.snapped ? "true" : "false", r.loopBeats, opt (r.unsnappedBpm).c_str(), opt (r.seamCorrelation).c_str(), r.onsets, c.c_str());
    }
    else if (mode == "key")
    {
        const auto r = detectKey (x.data(), n, rate);
        std::string c = "[";
        for (std::size_t i = 0; i < r.candidates.size(); ++i)
            c += (i ? ", [" : "[") + std::to_string (r.candidates[i].tonic) + ", " + str (r.candidates[i].minor ? "minor" : "major") + ", " + num (r.candidates[i].r) + "]";
        c += "]";
        std::printf ("{\"method\": %s, \"gate\": %s, \"name\": %s, \"score\": %s, \"margin\": %s, \"tuning_cents\": %s, "
                     "\"harmonic_ratio\": %s, \"harmonic_change\": %s, \"candidates\": %s}\n",
                     str (r.method).c_str(), str (r.gate).c_str(), r.tonic ? str (r.name()).c_str() : "null", opt (r.score).c_str(), opt (r.margin).c_str(),
                     opt (r.tuningCents).c_str(), opt (r.harmonicRatio).c_str(), opt (r.harmonicChange).c_str(), c.c_str());
    }
    else if (mode == "octave" && argc >= 5)
    {
        const auto r = checkOctave (x.data(), n, rate, std::atof (argv[4]));
        std::printf ("{\"method\": %s, \"verdict\": %s, \"shift\": %s, \"sub_ratio\": %s, \"odd_ratio\": %s, \"explained\": %s, "
                     "\"explained_half\": %s, \"explained_double\": %s, \"sub_octave_db\": %s, \"octave_stack\": %s, \"partials\": %d}\n",
                     str (r.method).c_str(), str (r.verdict).c_str(), r.shiftSemitones ? std::to_string (*r.shiftSemitones).c_str() : "null",
                     num (r.subRatio).c_str(), num (r.oddRatio).c_str(), num (r.explained).c_str(), num (r.explainedHalf).c_str(),
                     num (r.explainedDouble).c_str(), num (r.subOctaveDb).c_str(), r.octaveStack ? "true" : "false", r.partials);
    }
    else { std::fprintf (stderr, "unknown mode %s\n", mode.c_str()); return 2; }
    return 0;
}
