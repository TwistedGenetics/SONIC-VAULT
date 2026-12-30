// The product's own render for the measurements in tests/dsp/svf and tests/dsp/transient (tool.py). Test tool, never shipped. Jobs are lines:
//   render <rate> <channels> <encode 0|1> <in: planar float32> <out: planar float64> <effect> [+ <effect> ...]
//     effect: [bypass] filter <shape> <cutoff> <resonance> <slope>  |  [bypass] transient <attack> <sustain> <speed or ->
//     answers "ok", with encode "ok <clipped at 16 bit> <clipped at 24 bit> <over in float>", or "refused <code>: <message>"
//   decay <noise|square> <rate> <most frames> filter ...   the filter's own state after 10 s of full scale: "ok <frames of silence until all is 0, -1: not in time or not finite>"
//   time <rate> filter ...   "ok <seconds for 10 s of noise> <seconds for the 10 s of silence after it>", the median of 5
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
#include <fstream>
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

int main()
{
    for (std::string line; std::getline (std::cin, line);)
    {
        std::istringstream in (line);
        std::string what; in >> what;
        std::cout << (what == "render" ? rendered (in) : what == "decay" ? decay (in) : what == "time" ? timed (in) : what == "cost" ? cost (in) : std::string ("refused: no such job")) << std::endl;
    }
}
