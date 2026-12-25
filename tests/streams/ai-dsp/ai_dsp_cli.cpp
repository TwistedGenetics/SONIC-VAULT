// Command-line runner of the C++ DSP ports for the Python parity harness (prototypes/ai-dsp/port_parity.py).
// Stream D. Reads raw little-endian float32 mono and prints one JSON object. Tests and tools only.
//   sv_ai_dsp_cli tempo  <file.f32> <sample rate> [0.2.0|0.3.1|0.4.0|0.4.1|0.4.2|0.5.0|0.6.0|0.7.0]   (default 0.4.0)
//   sv_ai_dsp_cli key    <file.f32> <sample rate> [0.2.0|0.3.0|0.4.0|0.5.0|0.6.0]   (default 0.3.0)
//   sv_ai_dsp_cli octave <file.f32> <sample rate> <f0 Hz>
//   sv_ai_dsp_cli track  <file.f32> <sample rate>
//   sv_ai_dsp_cli poly   <file.f32> <sample rate> <f0 Hz>
//   sv_ai_dsp_cli root   <file.f32> <sample rate> [0.3.0|0.4.0|0.5.0|0.6.0]   (default 0.3.0)
//   sv_ai_dsp_cli written <file.f32> <sample rate> <written pc> <written octave|none> <c3|c4>
//                        (root-note/0.4.0, then written-compare/0.1.0 and 0.2.0 on its measurement)
//   sv_ai_dsp_cli resample <file.f32> <sample rate>   (to 22.05 kHz, the analysis rate; for reference_bounds.py)
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Spectral.h"
#include "sv/analysis/ml_Tempo.h"
#include "sv/analysis/ml_WrittenNote.h"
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
static std::string optInt (const std::optional<int>& v) { return v ? std::to_string (*v) : "null"; }
static std::string list (const std::vector<double>& v)
{
    std::string s = "[";
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + num (v[i]);
    return s + "]";
}
static std::string octaveJson (const OctaveCheckResult& r)
{
    return "{\"method\": " + str (r.method) + ", \"verdict\": " + str (r.verdict) + ", \"shift\": " + optInt (r.shiftSemitones)
           + ", \"sub_ratio\": " + num (r.subRatio) + ", \"odd_ratio\": " + num (r.oddRatio) + ", \"explained\": " + num (r.explained)
           + ", \"explained_half\": " + num (r.explainedHalf) + ", \"explained_double\": " + num (r.explainedDouble)
           + ", \"sub_octave_db\": " + num (r.subOctaveDb) + ", \"octave_stack\": " + (r.octaveStack ? "true" : "false")
           + ", \"partials\": " + std::to_string (r.partials) + "}";
}
static std::string polyJson (const PolyphonyResult& r)
{
    return "{\"method\": " + str (r.method) + ", \"verdict\": " + str (r.verdict) + ", \"explained\": " + num (r.explained)
           + ", \"lowest_strong_harmonic\": " + optInt (r.lowestStrongHarmonic) + "}";
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage: %s tempo|key|octave|track|poly|root|resample file.f32 rate [f0]\n", argv[0]); return 2; }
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
        TempoSettings settings;
        if (argc >= 5 && std::string (argv[4]) == "0.2.0") settings.method = TempoMethod::v020;
        if (argc >= 5 && std::string (argv[4]) == "0.3.1") settings.method = TempoMethod::v031;
        if (argc >= 5 && std::string (argv[4]) == "0.4.1") settings.method = TempoMethod::v041;
        if (argc >= 5 && std::string (argv[4]) == "0.4.2") settings.method = TempoMethod::v042;
        if (argc >= 5 && std::string (argv[4]) == "0.5.0") settings.method = TempoMethod::v050;
        if (argc >= 5 && std::string (argv[4]) == "0.6.0") settings.method = TempoMethod::v060;
        if (argc >= 5 && std::string (argv[4]) == "0.7.0") settings.method = TempoMethod::v070;
        if (argc >= 5 && std::string (argv[4]) == "0.8.0") settings.method = TempoMethod::v080;
        const auto r = estimateTempo (x.data(), n, rate, settings);
        std::string c = "[";
        for (std::size_t i = 0; i < r.candidates.size(); ++i)
            c += (i ? ", [" : "[") + num (r.candidates[i].bpm) + ", " + opt (r.candidates[i].salience) + "]";
        c += "]";
        std::printf ("{\"method\": %s, \"gate\": %s, \"bpm\": %s, \"score\": %s, \"family_score\": %s, \"snapped\": %s, "
                     "\"loop_beats\": %d, \"unsnapped_bpm\": %s, \"seam_correlation\": %s, \"onsets\": %d, \"candidates\": %s, "
                     "\"half_beat\": %s, \"loop_evidence\": %s, \"gate_bpm\": %s, \"sparse_loop\": %s, \"grid_alignment\": %s, \"bar_repeat\": %s, "
                     "\"hits\": %s, \"percussive_share\": %s, \"phrase_evidence\": %s, \"phrase_seam\": %s, \"grid_phase\": %s, \"snap_vetoed\": %s}\n",
                     str (r.method).c_str(), str (r.gate).c_str(), opt (r.bpm).c_str(), opt (r.score).c_str(), opt (r.familyScore).c_str(),
                     r.snapped ? "true" : "false", r.loopBeats, opt (r.unsnappedBpm).c_str(), opt (r.seamCorrelation).c_str(), r.onsets, c.c_str(),
                     r.halfBeat ? "true" : "false", r.loopEvidence ? "true" : "false", opt (r.gateBpm).c_str(),
                     r.sparseLoop ? "true" : "false", opt (r.gridAlignment).c_str(), opt (r.barRepeat).c_str(), optInt (r.hits).c_str(),
                     opt (r.percussiveShare).c_str(), r.phraseEvidence.empty() ? "null" : str (r.phraseEvidence).c_str(),
                     opt (r.phraseSeam).c_str(), opt (r.gridPhase).c_str(), r.snapVetoed ? "true" : "false");
    }
    else if (mode == "key")
    {
        const std::string kv = argc >= 5 ? std::string (argv[4]) : std::string ("0.3.0");
        const auto r = detectKey (x.data(), n, rate, KeyProfile::krumhansl,
                                  kv == "0.2.0" ? KeyMethod::v020 : kv == "0.4.0" ? KeyMethod::v040 : kv == "0.5.0" ? KeyMethod::v050
                                  : kv == "0.6.0" ? KeyMethod::v060 : KeyMethod::v030);
        std::string pair = "[";
        for (std::size_t i = 0; i < r.relativePair.size(); ++i)
            pair += (i ? ", [" : "[") + std::to_string (r.relativePair[i].tonic) + ", " + str (r.relativePair[i].minor ? "minor" : "major") + ", " + num (r.relativePair[i].r) + "]";
        pair += "]";
        std::string bass = "null";
        if (r.bassChroma) bass = list (std::vector<double> (r.bassChroma->begin(), r.bassChroma->end()));
        std::string c = "[";
        for (std::size_t i = 0; i < r.candidates.size(); ++i)
            c += (i ? ", [" : "[") + std::to_string (r.candidates[i].tonic) + ", " + str (r.candidates[i].minor ? "minor" : "major") + ", " + num (r.candidates[i].r) + "]";
        c += "]";
        std::string sp = "[";
        for (std::size_t i = 0; i < r.scalePairs.size(); ++i)
            sp += (i ? ", [" : "[") + std::to_string (r.scalePairs[i].majorTonic) + ", " + std::to_string (r.scalePairs[i].minorTonic) + ", "
                  + num (r.scalePairs[i].outside) + "]";
        sp += "]";
        std::printf ("{\"method\": %s, \"gate\": %s, \"name\": %s, \"score\": %s, \"margin\": %s, \"tuning_cents\": %s, "
                     "\"harmonic_ratio\": %s, \"harmonic_change\": %s, \"candidates\": %s, \"opening_bass\": %s, \"tonic_evidence\": %s, "
                     "\"single_series\": %s, \"relative_pair\": %s, \"bass_chroma\": %s, \"scale_pairs\": %s, \"one_chord\": %s}\n",
                     str (r.method).c_str(), str (r.gate).c_str(), r.tonic ? str (r.name()).c_str() : "null", opt (r.score).c_str(), opt (r.margin).c_str(),
                     opt (r.tuningCents).c_str(), opt (r.harmonicRatio).c_str(), opt (r.harmonicChange).c_str(), c.c_str(),
                     optInt (r.openingBass).c_str(), r.tonicEvidence.empty() ? "null" : str (r.tonicEvidence).c_str(),
                     r.singleSeries ? (*r.singleSeries ? "true" : "false") : "null", pair.c_str(), bass.c_str(), sp.c_str(),
                     r.oneChord ? (*r.oneChord ? "true" : "false") : "null");
    }
    else if (mode == "octave" && argc >= 5)
        std::printf ("%s\n", octaveJson (checkOctave (x.data(), n, rate, std::strtod (argv[4], nullptr))).c_str());
    else if (mode == "poly" && argc >= 5)
        std::printf ("%s\n", polyJson (checkPolyphony (x.data(), n, rate, std::strtod (argv[4], nullptr))).c_str());
    else if (mode == "track")
    {
        const auto t = trackPitch (x.data(), n, rate);
        std::printf ("{\"method\": %s, \"times\": %s, \"f0\": %s, \"voiced_prob\": %s, \"rms_db\": %s}\n", str (t.method).c_str(),
                     list (t.times).c_str(), list (t.f0).c_str(), list (t.voicedProb).c_str(), list (t.rmsDb).c_str());
    }
    else if (mode == "root")
    {
        const std::string rv = argc >= 5 ? std::string (argv[4]) : std::string ("0.3.0");
        const auto r = estimateRootNote (x.data(), n, rate, true,
                                         rv == "0.4.0" ? RootNoteMethod::v040 : rv == "0.5.0" ? RootNoteMethod::v050
                                         : rv == "0.6.0" ? RootNoteMethod::v060 : RootNoteMethod::v030);
        std::string oc = "[";
        for (std::size_t i = 0; i < r.octaveCandidates.size(); ++i)
            oc += (i ? ", [" : "[") + std::to_string (r.octaveCandidates[i].midi) + ", " + num (r.octaveCandidates[i].explained) + ", "
                  + opt (r.octaveCandidates[i].partialDb) + "]";
        oc += "]";
        std::string runs = "[", locks = "[";
        for (std::size_t i = 0; i < r.runs.size(); ++i)
            runs += (i ? ", [" : "[") + num (r.runs[i].startSeconds) + ", " + num (r.runs[i].endSeconds) + ", " + num (r.runs[i].medianHz) + "]";
        for (std::size_t i = 0; i < r.harmonicLocks.size(); ++i) locks += (i ? ", " : "") + std::to_string (r.harmonicLocks[i]);
        std::printf ("{\"method\": %s, \"gate\": %s, \"root_midi\": %s, \"cents\": %s, \"settled_hz\": %s, \"main_hz\": %s, "
                     "\"attack_hz\": %s, \"glide_cents\": %s, \"pitch_class\": %s, \"score\": %s, \"octave_corrected\": %d, "
                     "\"octave\": %s, \"poly\": %s, \"runs\": %s], \"harmonic_locks\": %s], \"octave_candidates\": %s, "
                     "\"series_hz\": %s, \"series_explained\": %s, \"spectral_flatness\": %s}\n",
                     str (r.method).c_str(), str (r.gate).c_str(), optInt (r.rootMidi).c_str(), opt (r.cents).c_str(), opt (r.settledHz).c_str(),
                     opt (r.mainHz).c_str(), opt (r.attackHz).c_str(), opt (r.glideCents).c_str(), optInt (r.pitchClass).c_str(), opt (r.score).c_str(),
                     r.octaveCorrected, r.octave ? octaveJson (*r.octave).c_str() : "null", r.poly ? polyJson (*r.poly).c_str() : "null",
                     runs.c_str(), locks.c_str(), oc.c_str(), opt (r.seriesHz).c_str(), opt (r.seriesExplained).c_str(),
                     opt (r.spectralFlatness).c_str());
    }
    else if (mode == "written" && argc >= 7)
    {
        const auto r = estimateRootNote (x.data(), n, rate, true, RootNoteMethod::v040);
        const int pc = std::atoi (argv[4]);
        const std::optional<int> oct = std::string (argv[5]) == "none" ? std::nullopt : std::optional<int> (std::atoi (argv[5]));
        const bool c3 = std::string (argv[6]) == "c3";
        if (! r.settledHz) { std::printf ("{\"gate\": %s, \"v010\": null, \"v020\": null}\n", str (r.gate).c_str()); return 0; }
        const double midi = 69.0 + 12.0 * std::log2 (*r.settledHz / 440.0);
        const OctaveCheckResult* oc = r.octave ? &*r.octave : nullptr;
        auto json = [&] (const WrittenComparison& w)
        {
            return "{\"method\": " + str (w.method) + ", \"relation\": " + str (w.relation) + ", \"measured\": " + std::to_string (w.measured)
                   + ", \"evidence_db\": " + opt (w.evidenceDb) + "}";
        };
        std::printf ("{\"gate\": %s, \"measured_midi\": %s, \"v010\": %s, \"v020\": %s}\n", str (r.gate).c_str(), num (midi).c_str(),
                     json (compareWithWritten (midi, oc, pc, oct, c3)).c_str(), json (compareWithWritten (midi, oc, pc, oct, c3, &r.octaveCandidates)).c_str());
    }
    else if (mode == "resample")
    {
        const std::vector<double> xd (x.begin(), x.end());
        std::printf ("{\"rate\": 22050, \"y\": %s}\n", list (resampleTo (xd, rate, 22050)).c_str());
    }
    else { std::fprintf (stderr, "unknown mode %s\n", mode.c_str()); return 2; }
    return 0;
}
