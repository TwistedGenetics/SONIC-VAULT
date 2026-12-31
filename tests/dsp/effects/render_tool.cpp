// The product's own render for the measurements in tests/dsp/svf and tests/dsp/transient (tool.py). Test tool, never shipped. Jobs are lines:
//   render <rate> <channels> <encode 0|1> <in: planar float32> <out: planar float64> <effect> [+ <effect> ...]
//     effect: [bypass] filter <shape> <cutoff> <resonance> <slope>  |  [bypass] transient <attack> <sustain> <speed or ->
//     answers "ok", with encode "ok <clipped at 16 bit> <clipped at 24 bit> <over in float>", or "refused <code>: <message>"
//   export <rate> <channels> <in> <out> <WAV out> <effect> [+ ...]   as render, and the bytes of the product's 32-bit float WAV of it
//   chain <rate> <channels> <in> <out> <semitones> <Akai ratio or -> <reverse 0|1> <fade in> <fade out, output frames, linear> <gain dB> <peak normalise dBFS or -> <effect> [+ ...], or "none"
//     the whole chain; effects here also: width <w>, peak <f> <dB> <q>. Answers "ok <frames>"
//   decay <noise|square> <rate> <most frames> filter ...   the filter's own state after 10 s of full scale: "ok <frames of silence until all is 0, -1: not in time or not finite>"
//   time <rate> filter ...   "ok <seconds for 10 s of noise> <seconds for the 10 s of silence after it>", the median of 5
//   pairs <rate> <channels> <rounds> <in 1> <in 2> <in 3> <effect> [+ ...], or "none"   renderAudio of the three sounds directly after each other, one round that is not
//     counted and then <rounds>, every second one the other way round: "ok" and for each sound the wall seconds of all rounds, then the seconds of this thread's processor time
//   cost <rate> <channels> <in> <effect> [+ ...], or "none"   "ok <seconds, median of 5, of renderAudio> <frames of the result> <frames of the source>"
#include "sv/dsp/Svf.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Encode.h"
#include "sv/render/Render.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace sv;
namespace rc = sv::recipe;

static std::vector<rc::Effect> effectsOf (std::istream& in)
{
    std::vector<rc::Effect> out;
    for (std::string word; in >> word;)
    {
        if (word == "+" || word == "none") continue;
        rc::Effect e;
        e.id = "11111111-2222-4333-8444-00000000000" + std::to_string (out.size());
        if (word == "bypass") { e.bypass = true; in >> word; }
        if (word == "filter")
        {
            rc::FilterParams p; std::string s; in >> s >> p.cutoffHz >> p.resonance >> p.slopeDbOct;
            for (auto v : { rc::FilterShape::lowpass, rc::FilterShape::highpass, rc::FilterShape::bandpass, rc::FilterShape::notch }) if (s == rc::toString (v)) p.shape = v;
            e.algorithm = "tg.svf/1"; e.params = p;
        }
        else if (word == "width") { rc::StereoWidthParams p; in >> p.width; e.algorithm = "tg.width/1"; e.params = p; }
        else if (word == "peak")
        {
            rc::EqBand b; b.kind = rc::EqBandKind::peak; in >> b.freqHz >> b.gainDb >> b.q;
            rc::EqParams p; p.bands = { b }; e.algorithm = "tg.eq.biquad/1"; e.params = p;
        }
        else
        {
            rc::TransientParams p; std::string speed; in >> p.attackDb >> p.sustainDb >> speed;
            if (speed != "-") p.speed = std::stod (speed);
            e.algorithm = "tg.transient/1"; e.params = p;
        }
        out.push_back (e);
    }
    return out;
}

static dsp::Svf svfOf (const rc::Effect& e, double rate)
{
    const auto& p = std::get<rc::FilterParams> (e.params);
    const auto shape = p.shape == rc::FilterShape::lowpass ? dsp::SvfShape::lowpass : p.shape == rc::FilterShape::highpass ? dsp::SvfShape::highpass
                     : p.shape == rc::FilterShape::bandpass ? dsp::SvfShape::bandpass : dsp::SvfShape::notch;
    return { shape, p.cutoffHz, p.resonance, (int) p.slopeDbOct, rate };
}

struct Noise { std::uint64_t x = 6909; double next() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (double) (x >> 12) / 2251799813685248.0 - 1; } };

static render::SourcePcm soundOf (const std::string& from, int rate, int channels)
{
    render::SourcePcm pcm;
    pcm.sampleRate = rate;
    std::ifstream f (from, std::ios::binary | std::ios::ate);
    const auto frames = (std::size_t) f.tellg() / 4 / (std::size_t) channels;
    f.seekg (0);
    pcm.channels.assign ((std::size_t) channels, std::vector<float> (frames));
    for (auto& c : pcm.channels) f.read ((char*) c.data(), (std::streamsize) (frames * 4));
    return pcm;
}
static rc::Recipe recipeOf (const render::SourcePcm& pcm, std::istream& in)
{
    auto r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", render::pcmHash (pcm), pcm.sampleRate, (std::int64_t) pcm.channels.size(), pcm.frames() });
    r.effects = effectsOf (in);
    return r;
}

static std::string rendered (std::istream& in)
{
    int rate, channels, encode; std::string from, to;
    in >> rate >> channels >> encode >> from >> to;
    const auto pcm = soundOf (from, rate, channels);
    const auto r = recipeOf (pcm, in);
    const auto out = render::renderAudio (pcm, r);
    if (! out.ok()) return "refused " + out.error().code + ": " + out.error().message;
    std::ofstream o (to, std::ios::binary);
    for (const auto& c : out->channels) o.write ((const char*) c.data(), (std::streamsize) (c.size() * 8));
    if (! encode) return "ok";
    std::string answer = "ok";
    for (int bits : { 16, 24, 32 })
    {
        render::EncodeStats s;
        render::encodeWav (*out, { rate, bits, bits == 32, channels, "none", "wav", {} }, &s);
        answer += " " + std::to_string (bits == 32 ? s.overSamples : s.clippedSamples);
    }
    return answer;
}

static std::string exported (std::istream& in)
{
    int rate, channels; std::string from, to, wav;
    in >> rate >> channels >> from >> to >> wav;
    const auto pcm = soundOf (from, rate, channels);
    const auto out = render::renderAudio (pcm, recipeOf (pcm, in));
    if (! out.ok()) return "refused " + out.error().code + ": " + out.error().message;
    std::ofstream o (to, std::ios::binary);
    for (const auto& c : out->channels) o.write ((const char*) c.data(), (std::streamsize) (c.size() * 8));
    const auto bytes = render::encodeWav (*out, { rate, 32, true, channels, "none", "wav", {} }, nullptr);
    std::ofstream w (wav, std::ios::binary);
    w.write ((const char*) bytes.data(), (std::streamsize) bytes.size());
    return "ok";
}

static std::string chain (std::istream& in)
{
    int rate, channels, reverse; std::string from, to, ratio, target; double semitones, gain; std::int64_t fadeIn, fadeOut;
    in >> rate >> channels >> from >> to >> semitones >> ratio >> reverse >> fadeIn >> fadeOut >> gain >> target;
    const auto pcm = soundOf (from, rate, channels);
    auto r = recipeOf (pcm, in);
    r.pitch.transposeSemitones = (std::int64_t) semitones;
    r.region.reverse = reverse != 0;
    if (ratio != "-") { r.time.mode = rc::TimeMode::ratio; r.time.ratio = std::stod (ratio); r.time.algorithm = rc::TimeAlgorithm::akaiClassic; r.time.akai = rc::AkaiParams {}; r.time.akai->cycleLength = 400; }
    r.envelope.fadeIn.frames = fadeIn;
    r.envelope.fadeOut.frames = fadeOut;
    r.level.gainDb = gain;
    if (target != "-") { r.level.normalise.mode = rc::NormaliseMode::peak; r.level.normalise.target = std::stod (target); }
    const auto out = render::renderAudio (pcm, r);
    if (! out.ok()) return "refused " + out.error().code + ": " + out.error().message;
    std::ofstream o (to, std::ios::binary);
    for (const auto& c : out->channels) o.write ((const char*) c.data(), (std::streamsize) (c.size() * 8));
    return "ok " + std::to_string (out->frames());
}

static std::string decay (std::istream& in)
{
    std::string sound; double rate; std::int64_t most;
    in >> sound >> rate >> most;
    const auto e = effectsOf (in);
    auto f = svfOf (e.at (0), rate);
    const double fc = std::get<rc::FilterParams> (e[0].params).cutoffHz;
    Noise noise;
    for (std::int64_t n = 0; n < (std::int64_t) (10 * rate); ++n)
        if (! std::isfinite (f.process (sound == "noise" ? noise.next() : std::fmod (fc * ((double) n + 0.5) / rate, 1) < 0.5 ? 1 : -1))) return "ok -1";
    for (std::int64_t n = 0; n <= most; ++n)
    {
        if (f.atRest()) return "ok " + std::to_string (n);
        if (! std::isfinite (f.process (0))) return "ok -1";
    }
    return "ok -1";
}

static std::string timed (std::istream& in)
{
    double rate; in >> rate;
    const auto e = effectsOf (in);
    std::vector<double> loud, silent;
    volatile double keep = 0;
    std::vector<double> x ((std::size_t) (10 * rate));
    Noise noise;
    for (auto& v : x) v = noise.next();
    for (int i = 0; i < 5; ++i)
    {
        auto f = svfOf (e.at (0), rate);
        const auto a = std::chrono::steady_clock::now();
        for (double v : x) keep = f.process (v);
        const auto b = std::chrono::steady_clock::now();
        for (std::size_t n = 0; n < x.size(); ++n) keep = f.process (0);
        const auto c = std::chrono::steady_clock::now();
        loud.push_back (std::chrono::duration<double> (b - a).count()); silent.push_back (std::chrono::duration<double> (c - b).count());
    }
    std::sort (loud.begin(), loud.end()); std::sort (silent.begin(), silent.end());
    std::ostringstream o; o << "ok " << loud[2] << " " << silent[2];
    return o.str();
}

static std::string cost (std::istream& in)
{
    int rate, channels; std::string from;
    in >> rate >> channels >> from;
    const auto pcm = soundOf (from, rate, channels);
    const auto r = recipeOf (pcm, in);
    std::vector<double> took; std::int64_t frames = 0;
    for (int i = 0; i < 5; ++i)
    {
        const auto a = std::chrono::steady_clock::now();
        const auto out = render::renderAudio (pcm, r);
        took.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count());
        if (! out.ok()) return "refused " + out.error().code + ": " + out.error().message;
        frames = out->frames();
    }
    std::sort (took.begin(), took.end());
    std::ostringstream o; o << "ok " << took[2] << " " << frames << " " << pcm.frames();
    return o.str();
}

/** The processor time of this thread, in seconds. */
static double processorTime()
{
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return (double) t.tv_sec + (double) t.tv_nsec * 1e-9;
#else
    return (double) std::clock() / CLOCKS_PER_SEC;
#endif
}

static std::string pairs (std::istream& in)
{
    int rate, channels, rounds; std::string from[3];
    in >> rate >> channels >> rounds >> from[0] >> from[1] >> from[2];
    std::string effects;
    std::getline (in, effects);
    std::vector<render::SourcePcm> pcm;
    std::vector<rc::Recipe> recipes;
    for (const auto& f : from) { std::istringstream e (effects); pcm.push_back (soundOf (f, rate, channels)); recipes.push_back (recipeOf (pcm.back(), e)); }
    std::vector<double> wall[3], processor[3];
    for (int round = 0; round <= rounds; ++round)
        for (int i = 0; i < 3; ++i)
        {
            const auto k = (std::size_t) (round % 2 ? i : 2 - i);
            const double p = processorTime();
            const auto a = std::chrono::steady_clock::now();
            const auto out = render::renderAudio (pcm[k], recipes[k]);
            const auto b = std::chrono::steady_clock::now();
            const double q = processorTime();
            if (! out.ok()) return "refused " + out.error().code + ": " + out.error().message;
            if (round > 0) { wall[k].push_back (std::chrono::duration<double> (b - a).count()); processor[k].push_back (q - p); }
        }
    std::ostringstream o; o << "ok" << std::setprecision (9);
    for (int k = 0; k < 3; ++k) { for (double t : wall[k]) o << " " << t; for (double t : processor[k]) o << " " << t; }
    return o.str();
}

int main()
{
    for (std::string line; std::getline (std::cin, line);)
    {
        std::istringstream in (line);
        std::string what; in >> what;
        std::cout << (what == "render" ? rendered (in) : what == "export" ? exported (in) : what == "chain" ? chain (in) : what == "decay" ? decay (in) : what == "time" ? timed (in) : what == "cost" ? cost (in) : what == "pairs" ? pairs (in) : std::string ("refused: no such job")) << std::endl;
    }
}
