// Dither policy (owner direction D-55, review-04 finding 2; PROPOSED, NOT ACCEPTED: the reviewer decides).
// docs/parallel/review-04/stream-3.md "Dither policy (proposed, for ChatGPT)" has the table these tests follow.
//
// Two kinds of test:
//   "dither measurements": what Stream C's real renderer (sv::render::FileRenderer, C4) writes for each
//      case with dither "none" and "tpdf", measured from the written files. The numbers are printed (run
//      the test binary with "[dither]" to see them) and compared with the analytic values below.
//   "dither policy": what the export planner asks for in each row of the policy table, and, through the
//      real renderer and Stream F's render store, what an export item's file then contains.
//
// Expected values (in LSB of the output word; e = written integer - the unquantised value in LSB):
//   exact         e = 0 for every sample.
//   rounded       no dither, values not on the integer steps: e uniform in [-1/2, 1/2], variance 1/12 = 0.0833.
//   TPDF once     triangular dither of 2 LSB peak to peak (u1 - u2, variance 1/6, RMS 0.408 LSB) added before
//                 rounding: e has mean 0, variance 1/6 + 1/12 = 1/4 (RMS 0.5 LSB), |e| < 1.5, independent of
//                 the signal. Source: Lipshitz, Wannamaker and Vanderkooy, "Quantization and Dither: A
//                 Theoretical Survey", J. Audio Eng. Soc. 40 (5), 1992 (total error variance Delta^2 / 4 for
//                 triangular dither of 2 LSB peak to peak); the renderer's own statement of it is
//                 modules/sv_render/include/sv/render/Encode.h (method tg.tpdf/1).
//   TPDF twice    a second application at the same word length: the already-integer value moves by -1, 0, +1
//                 with probability 1/8, 3/4, 1/8 (variance 1/4), so the total is 1/4 + 1/4 = 1/2: doubled.
// The independent reference never comes from the code under test's integer path: it is the analytic signal,
// the integers written into the source file, or (after sample-rate conversion or a recipe, where no closed
// form is used) the same conversion written as 32-bit float without dither, whose own rounding is below
// 0.04 LSB of 24 bits for this signal (|x| <= 0.25, float32 spacing 2^-26).
#include "ExportTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/export/Planner.h"
#include "sv/export/RenderCache.h"
#include "sv/export/Rendering.h"
#include "sv/recipe/Recipe.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace svtest;
using namespace svtest::exp;
namespace ex = sv::exp;
namespace c = sv::contracts;
namespace rc = sv::recipe;

namespace {

constexpr int frames = 88200;
constexpr double pi = 3.14159265358979323846;

/** The test signal: two sines that are not harmonically related, peak 0.25 of full scale. */
double signalAt (int n, int channel, double rate)
{
    return 0.20 * std::sin (2 * pi * 997.0 * n / rate + 0.3 * channel) + 0.05 * std::sin (2 * pi * 3301.7 * n / rate + 1.0 + channel);
}

struct Wav
{
    int rate = 0, channels = 0, bits = 0;
    bool isFloat = false;
    std::vector<double> v;      // integers in LSB of the file's own word, or float values
    std::string data;           // the data chunk's bytes
};

Wav readWav (const fs::path& file)
{
    const std::string b = readBytes (file);
    Wav w;
    REQUIRE (b.size() > 12);
    REQUIRE (b.substr (0, 4) == "RIFF");
    auto u16 = [&] (std::size_t at) { return (std::uint32_t) (unsigned char) b[at] | ((std::uint32_t) (unsigned char) b[at + 1] << 8); };
    auto u32 = [&] (std::size_t at) { return u16 (at) | (u16 (at + 2) << 16); };
    for (std::size_t at = 12; at + 8 <= b.size();)
    {
        const std::string id = b.substr (at, 4);
        const std::size_t size = u32 (at + 4);
        if (id == "fmt ")
        {
            w.isFloat = u16 (at + 8) == 3;
            w.channels = (int) u16 (at + 10);
            w.rate = (int) u32 (at + 12);
            w.bits = (int) u16 (at + 22);
        }
        else if (id == "data") w.data = b.substr (at + 8, size);
        at += 8 + size + (size & 1);
    }
    REQUIRE (w.bits > 0);
    const std::size_t bytes = (std::size_t) w.bits / 8;
    for (std::size_t at = 0; at + bytes <= w.data.size(); at += bytes)
    {
        if (w.isFloat) { float f; std::memcpy (&f, w.data.data() + at, 4); w.v.push_back ((double) f); continue; }
        std::int64_t q = 0;
        for (std::size_t k = 0; k < bytes; ++k) q |= (std::int64_t) (unsigned char) w.data[at + k] << (8 * k);
        if (q & (std::int64_t (1) << (w.bits - 1))) q -= std::int64_t (1) << w.bits;
        w.v.push_back ((double) q);
    }
    return w;
}

/** An integer source whose samples are exactly the given integers (the support writer scales by 2^(b-1) - 1). */
void writeIntWav (const fs::path& file, const std::vector<std::int32_t>& q, int rate, int channels, int bits)
{
    std::string data;
    for (auto s : q) for (int k = 0; k < bits / 8; ++k) data += (char) (((std::uint32_t) s >> (8 * k)) & 0xff);
    std::string chunks = "fmt ";
    put32 (chunks, 16); put16 (chunks, 1); put16 (chunks, (std::uint16_t) channels); put32 (chunks, (std::uint32_t) rate);
    put32 (chunks, (std::uint32_t) (rate * channels * bits / 8)); put16 (chunks, (std::uint16_t) (channels * bits / 8)); put16 (chunks, (std::uint16_t) bits);
    chunks += "data"; put32 (chunks, (std::uint32_t) data.size()); chunks += data;
    std::string out = "RIFF"; put32 (out, (std::uint32_t) (4 + chunks.size())); out += "WAVE"; out += chunks;
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (out.data(), (std::streamsize) out.size());
}

struct Stats
{
    std::size_t n = 0;
    double mean = 0, variance = 0, maxAbs = 0;
    std::size_t nonZero = 0;
};

/** e = out - reference, both in LSB of the output word. */
Stats errorStats (const std::vector<double>& out, const std::vector<double>& referenceLsb)
{
    Stats s;
    REQUIRE (out.size() == referenceLsb.size());
    REQUIRE (! out.empty());
    s.n = out.size();
    double sum = 0, sum2 = 0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double e = out[i] - referenceLsb[i];
        sum += e; sum2 += e * e;
        s.maxAbs = std::max (s.maxAbs, std::fabs (e));
        if (e != 0) ++s.nonZero;
    }
    s.mean = sum / (double) s.n;
    s.variance = sum2 / (double) s.n - s.mean * s.mean;
    return s;
}

std::vector<double> scaled (const std::vector<double>& v, double by)
{
    std::vector<double> o (v.size());
    for (std::size_t i = 0; i < v.size(); ++i) o[i] = v[i] * by;
    return o;
}

void print (const std::string& row, const Stats& s, const char* expected)
{
    std::printf ("DITHER | %-58s | n %6zu | mean %+9.5f | var %8.5f | rms %7.5f | max|e| %7.5f | nonzero %6zu | expect %s\n",
                 row.c_str(), s.n, s.mean, s.variance, std::sqrt (s.variance + s.mean * s.mean), s.maxAbs, s.nonZero, expected);
    std::fflush (stdout);
}

// The three shapes an error can have, with the tolerances used (n = 88200 or more: the standard error of a
// variance estimate is below 1 %; the limits are 5 %).
void checkExact (const Stats& s) { CHECK (s.nonZero == 0); CHECK (s.maxAbs == 0); }
void checkRounded (const Stats& s)
{
    CHECK (std::fabs (s.mean) < 0.01);
    CHECK (s.variance > (1.0 / 12) * 0.95); CHECK (s.variance < (1.0 / 12) * 1.05);
    CHECK (s.maxAbs <= 0.5 + 0.05);
}
void checkTpdfOnce (const Stats& s)
{
    CHECK (std::fabs (s.mean) < 0.01);
    CHECK (s.variance > 0.25 * 0.95); CHECK (s.variance < 0.25 * 1.05);
    CHECK (s.maxAbs < 1.5 + 0.05);
}
void checkTpdfTwice (const Stats& s)
{
    CHECK (std::fabs (s.mean) < 0.012);
    CHECK (s.variance > 0.5 * 0.95); CHECK (s.variance < 0.5 * 1.05);
}

struct Bench
{
    TempDir t;
    fs::path sources, out;
    sv::render::FileRenderer renderer;
    c::CancelToken go;
    int outputs = 0;
    std::map<std::string, std::string> before;

    Bench() : sources (t.path / "Library"), out (t.path / "Out"), renderer ({ t.path / "Library" })
    {
        fs::create_directories (sources);
        fs::create_directories (out);
    }
    ~Bench() { if (! before.empty()) CHECK (snapshot (sources) == before); }   // sources read-only (rule 1)
    void sealSources() { before = snapshot (sources); }

    fs::path intSource (const std::string& name, int bits, int rate = 44100, int channels = 1)
    {
        std::vector<std::int32_t> q;
        for (int n = 0; n < frames; ++n)
            for (int ch = 0; ch < channels; ++ch) q.push_back ((std::int32_t) std::llround (signalAt (n, ch, rate) * std::ldexp (1.0, bits - 1)));
        writeIntWav (sources / name, q, rate, channels, bits);
        return sources / name;
    }
    fs::path floatSource (const std::string& name, int rate = 44100, int channels = 1)
    {
        std::vector<float> x;
        for (int n = 0; n < frames; ++n)
            for (int ch = 0; ch < channels; ++ch) x.push_back ((float) signalAt (n, ch, rate));
        WavOptions o; o.bits = 32; o.isFloat = true;
        writeWav (sources / name, x, rate, channels, o);
        return sources / name;
    }
    fs::path fresh() { auto d = out / std::to_string (++outputs); fs::create_directories (d); return d; }

    c::RenderSettings settings (int bits, bool isFloat, const std::string& dither, double rate = 0) const
    {
        c::RenderSettings s;
        s.bitDepth = bits; s.floatOutput = isFloat; s.ditherMode = dither; s.sampleRate = rate;
        return s;
    }
    Wav convert (const fs::path& source, const c::RenderSettings& s)
    {
        auto reader = sv::audio::PcmReader::open (source);
        REQUIRE (reader.ok());
        auto r = renderer.convert (**reader, s, fresh(), go);
        INFO ((r.ok() ? std::string ("ok") : r.error().code + ": " + r.error().message));
        REQUIRE (r.ok());
        CHECK (r->clippedSamples == 0);
        return readWav (r->file);
    }
    Wav render (const fs::path& source, const rc::Recipe& recipe, const c::RenderSettings& s)
    {
        auto reader = sv::audio::PcmReader::open (source);
        REQUIRE (reader.ok());
        auto r = renderer.render (**reader, recipe, s, fresh(), go);
        INFO ((r.ok() ? std::string ("ok") : r.error().code + ": " + r.error().message));
        REQUIRE (r.ok());
        return readWav (r->file);
    }
    rc::Recipe neutral (const fs::path& source)
    {
        auto reader = sv::audio::PcmReader::open (source);
        REQUIRE (reader.ok());
        const auto& i = (*reader)->info();
        return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", i.pcmHash, (std::int64_t) i.sampleRate, i.channels, i.frames });
    }
};

double lsb (int bits) { return std::ldexp (1.0, bits - 1); }

} // namespace

TEST_CASE ("dither measurements: what the renderer writes with and without TPDF, case by case (raw numbers printed)", "[integration][export][dither]")
{
    Bench b;
    const auto f32 = b.floatSource ("float32.wav");
    const auto i24 = b.intSource ("int24.wav", 24);
    const auto i16 = b.intSource ("int16.wav", 16);
    b.sealSources();
    const Wav srcF = readWav (f32), src24 = readWav (i24), src16 = readWav (i16);
    REQUIRE (srcF.v.size() == (std::size_t) frames);

    SECTION ("word-length reduction: float -> 16, float -> 24, 24 -> 16")
    {
        struct Case { const char* name; fs::path file; const Wav* src; int bits; };
        for (const auto& k : { Case { "float32 -> 16", f32, &srcF, 16 }, Case { "float32 -> 24", f32, &srcF, 24 }, Case { "int24 -> 16", i24, &src24, 16 } })
        {
            // The unquantised value in output LSB, from the source file itself (float values, or integers / 2^(b-1)).
            const auto ref = scaled (k.src->v, k.src->isFloat ? lsb (k.bits) : lsb (k.bits) / lsb (k.src->bits));
            const auto none = errorStats (b.convert (k.file, b.settings (k.bits, false, "none")).v, ref);
            const auto tpdf = errorStats (b.convert (k.file, b.settings (k.bits, false, "tpdf")).v, ref);
            print (std::string (k.name) + ", dither none", none, "rounded: var 0.0833, max 0.5");
            print (std::string (k.name) + ", dither tpdf", tpdf, "TPDF once: var 0.25, max < 1.5");
            checkRounded (none);
            checkTpdfOnce (tpdf);
        }
    }

    SECTION ("the same word length and expansion: 16 -> 16, 24 -> 24, 16 -> 24, 16 -> 32, 24 -> 32 are exact without dither")
    {
        struct Case { const char* name; fs::path file; const Wav* src; int bits; };
        for (const auto& k : { Case { "int16 -> 16 (written again)", i16, &src16, 16 }, Case { "int24 -> 24 (written again)", i24, &src24, 24 },
                               Case { "int16 -> 24 (expansion)", i16, &src16, 24 }, Case { "int16 -> 32 (expansion)", i16, &src16, 32 },
                               Case { "int24 -> 32 (expansion)", i24, &src24, 32 } })
        {
            const auto ref = scaled (k.src->v, lsb (k.bits) / lsb (k.src->bits));   // the source's integers shifted: exact
            const Wav plain = b.convert (k.file, b.settings (k.bits, false, "none"));
            const auto none = errorStats (plain.v, ref);
            const auto tpdf = errorStats (b.convert (k.file, b.settings (k.bits, false, "tpdf")).v, ref);
            print (std::string (k.name) + ", dither none", none, "exact: 0");
            print (std::string (k.name) + ", dither tpdf", tpdf, "noise added to exact samples: var 0.25");
            checkExact (none);
            if (k.bits == k.src->bits) CHECK (plain.data == k.src->data);   // the audio bytes are the source's
            checkTpdfOnce (tpdf);                                          // what asking for dither here would do: only noise
        }
    }

    SECTION ("floating-point output is never dithered, whatever is asked")
    {
        const Wav none = b.convert (f32, b.settings (32, true, "none"));
        CHECK (none.isFloat);
        CHECK (none.data == srcF.data);                                       // float32 in, float32 out: the same sample bytes
        const auto s = errorStats (none.v, srcF.v);
        print ("float32 -> float32, dither none", s, "exact: 0");
        checkExact (s);
        // Asking the renderer for TPDF with float output: recorded as it behaves (refused, or written unchanged).
        auto reader = sv::audio::PcmReader::open (f32);
        REQUIRE (reader.ok());
        auto asked = b.renderer.convert (**reader, b.settings (32, true, "tpdf"), b.fresh(), b.go);
        if (asked.ok())
        {
            const Wav w = readWav (asked->file);
            const auto t = errorStats (w.v, srcF.v);
            print ("float32 -> float32, dither tpdf asked of the renderer", t, "exact: 0 (float is not dithered)");
            checkExact (t);
        }
        else
        {
            std::printf ("DITHER | float32 -> float32, dither tpdf asked of the renderer: refused with %s\n", asked.error().code.c_str());
            CHECK (asked.error().code == "unsupported_settings");
        }
        const Wav from16 = b.convert (i16, b.settings (32, true, "none"));
        const auto e = errorStats (from16.v, scaled (src16.v, 1.0 / lsb (16)));
        print ("int16 -> float32, dither none", e, "exact: 0");
        checkExact (e);
    }

    SECTION ("sample-rate conversion 44.1 -> 48 kHz, with and without a word-length change")
    {
        struct Case { const char* name; fs::path file; int bits; };
        for (const auto& k : { Case { "int16 44.1k -> 16 48k (rate only)", i16, 16 }, Case { "int16 44.1k -> 24 48k (rate and longer word)", i16, 24 },
                               Case { "int24 44.1k -> 16 48k (rate and shorter word)", i24, 16 }, Case { "float32 44.1k -> 16 48k", f32, 16 } })
        {
            const Wav reference = b.convert (k.file, b.settings (32, true, "none", 48000));   // the same conversion, not quantised
            REQUIRE (reference.rate == 48000);
            const auto ref = scaled (reference.v, lsb (k.bits));
            const auto none = errorStats (b.convert (k.file, b.settings (k.bits, false, "none", 48000)).v, ref);
            const auto tpdf = errorStats (b.convert (k.file, b.settings (k.bits, false, "tpdf", 48000)).v, ref);
            print (std::string (k.name) + ", dither none", none, "rounded: var 0.0833 (resampled values are not on the steps)");
            print (std::string (k.name) + ", dither tpdf", tpdf, "TPDF once: var 0.25");
            checkRounded (none);
            checkTpdfOnce (tpdf);
        }
    }

    SECTION ("processed audio (a recipe) rendered to integers; a neutral recipe")
    {
        auto gain = b.neutral (i16);
        gain.level.gainDb = -3.0;
        const auto refGain = scaled (b.render (i16, gain, b.settings (32, true, "none")).v, lsb (16));
        const auto none = errorStats (b.render (i16, gain, b.settings (16, false, "none")).v, refGain);
        const auto tpdf = errorStats (b.render (i16, gain, b.settings (16, false, "tpdf")).v, refGain);
        print ("int16, recipe gain -3 dB -> 16, dither none", none, "rounded: var 0.0833");
        print ("int16, recipe gain -3 dB -> 16, dither tpdf", tpdf, "TPDF once: var 0.25");
        checkRounded (none);
        checkTpdfOnce (tpdf);

        const auto same = b.neutral (i16);
        const auto neutralNone = errorStats (b.render (i16, same, b.settings (16, false, "none")).v, src16.v);
        const auto neutralTpdf = errorStats (b.render (i16, same, b.settings (16, false, "tpdf")).v, src16.v);
        print ("int16, neutral recipe -> 16, dither none", neutralNone, "exact: 0");
        print ("int16, neutral recipe -> 16, dither tpdf", neutralTpdf, "noise added to exact samples: var 0.25");
        checkExact (neutralNone);
        checkTpdfOnce (neutralTpdf);
    }

    SECTION ("the count by variance: a second TPDF stage at the same word length doubles the error variance")
    {
        const auto ref = scaled (srcF.v, lsb (16));
        auto reader = sv::audio::PcmReader::open (f32);
        REQUIRE (reader.ok());
        auto first = b.renderer.convert (**reader, b.settings (16, false, "tpdf"), b.fresh(), b.go);
        REQUIRE (first.ok());
        const auto once = errorStats (readWav (first->file).v, ref);
        const auto twice = errorStats (b.convert (first->file, b.settings (16, false, "tpdf")).v, ref);
        const auto onceThenPlain = errorStats (b.convert (first->file, b.settings (16, false, "none")).v, ref);
        print ("float32 -> 16 tpdf (one stage)", once, "TPDF once: var 0.25");
        print ("float32 -> 16 tpdf -> 16 tpdf (two stages)", twice, "TPDF twice: var 0.50");
        print ("float32 -> 16 tpdf -> 16 none (second stage exact)", onceThenPlain, "TPDF once: var 0.25");
        checkTpdfOnce (once);
        checkTpdfTwice (twice);
        checkTpdfOnce (onceThenPlain);
        CHECK (twice.variance / once.variance > 1.9);
        CHECK (twice.variance / once.variance < 2.1);
    }
}

namespace {

ex::PlannedItem itemFor (const fs::path& file, ex::ItemRef::Kind kind, ex::PlannedItem::Method method, const std::string& recipeHash = {})
{
    auto reader = sv::audio::PcmReader::open (file);
    REQUIRE (reader.ok());
    const Wav w = readWav (file);
    ex::PlannedItem p;
    p.method = method;
    p.info.ref = { kind, 1 };
    p.info.name = sv::pathToUtf8 (file.stem());
    p.info.originalFileName = sv::pathToUtf8 (file.filename());
    p.info.sourcePath = file;
    p.info.sourceContentHash = c::hashText (contentHashHex (file));
    p.info.sourcePcmHash = (*reader)->info().pcmHash;
    p.info.recipeHash = recipeHash;
    p.info.container = "wav";
    p.info.sampleRate = w.rate;
    p.info.bitDepth = w.bits;
    p.info.isFloat = w.isFloat;
    p.info.channels = w.channels;
    p.info.frames = (*reader)->info().frames;
    p.fileName = p.info.name + ".wav";
    p.relativePath = p.fileName;
    p.outputChannels = w.channels;
    return p;
}

ex::AudioTarget target (double rate, int bits, bool isFloat, const std::string& dither = "tpdf")
{
    ex::AudioTarget a;
    a.mode = ex::AudioTarget::Mode::convert;
    a.sampleRate = rate; a.bitDepth = bits; a.floatOutput = isFloat; a.ditherMode = dither;
    return a;
}

} // namespace

TEST_CASE ("dither policy: every row of the proposed table, the planner's decision and the file an export item gets", "[integration][export][dither]")
{
    Bench b;
    const auto f32 = b.floatSource ("float32.wav");
    const auto i24 = b.intSource ("int24.wav", 24);
    const auto i16 = b.intSource ("int16.wav", 16);
    b.sealSources();
    const Wav srcF = readWav (f32), src24 = readWav (i24), src16 = readWav (i16);

    ex::RenderCacheConfig cfg;
    cfg.cacheRoot = b.t.path / "Caches";
    cfg.keptRoot = b.t.path / "Rendered";
    cfg.indexDir = b.t.path / "AppData";
    cfg.libraryRoots = { b.sources };
    auto opened = ex::RenderCache::open (cfg);
    REQUIRE (opened.ok());
    auto& cache = **opened;
    const c::PinOwner owner { c::PinOwner::Kind::exportJob, "dither-policy" };
    const ex::PcmOpener openPcm = [] (const ex::ItemInfo& i) -> sv::Result<std::unique_ptr<c::PcmSource>>
    {
        auto r = sv::audio::PcmReader::open (i.sourcePath);
        if (! r) return r.error();
        return std::unique_ptr<c::PcmSource> (std::move (*r));
    };
    rc::Recipe recipe;
    const ex::RecipeLookup recipes = [&] (const ex::ItemInfo&) { return &recipe; };
    std::atomic<int> renders { 0 };
    // What an export item's file is: the planner's format, rendered through C4 into C6 as an export does.
    auto exported = [&] (const ex::PlannedItem& p, const ex::AudioTarget& a)
    {
        auto e = ex::renderToCache (p, a, cache, b.renderer, openPcm, recipes, owner, b.go, &renders);
        INFO ((e.ok() ? std::string ("ok") : e.error().code + ": " + e.error().message));
        REQUIRE (e.ok());
        return readWav (e->file);
    };
    using K = ex::ItemRef::Kind;
    using M = ex::PlannedItem::Method;

    SECTION ("row 1: a bit-perfect copy is never dithered and is the source's bytes")
    {
        const auto p = itemFor (i16, K::sample, M::copy);
        const auto f = ex::outputFormatFor (p, target (0, 0, false));
        CHECK (f.dither == "none");
        CHECK_FALSE (ex::reducesWordLength (p, f));
        auto fsys = ex::makeRealExportFs();
        ex::RenderingItemSource source (*fsys, cache, b.renderer, openPcm, recipes, target (0, 0, false), "dither-copy");
        auto in = source.open (p);
        REQUIRE (in.ok());
        std::string got;
        std::vector<char> buf (1 << 16);
        for (;;)
        {
            auto n = (*in)->read (buf.data(), buf.size());
            REQUIRE (n.ok());
            if (*n == 0) break;
            got.append (buf.data(), *n);
        }
        CHECK (got == readBytes (i16));   // byte-identical, header and all
        std::printf ("DITHER | policy row 1: copy of int16.wav: %zu bytes, identical to the source: %s\n", got.size(), got == readBytes (i16) ? "yes" : "NO");
    }

    SECTION ("rows 2 to 4: reductions are dithered once (24 -> 16, float -> 24, float -> 16)")
    {
        struct Case { const char* name; fs::path file; const Wav* src; int bits; };
        for (const auto& k : { Case { "policy row 2: int24 -> 16", i24, &src24, 16 }, Case { "policy row 3: float32 -> 24", f32, &srcF, 24 }, Case { "policy row 4: float32 -> 16", f32, &srcF, 16 } })
        {
            const auto p = itemFor (k.file, K::sample, M::render);
            const auto a = target (0, k.bits, false);
            CHECK (ex::outputFormatFor (p, a).dither == "tpdf");
            const auto s = errorStats (exported (p, a).v, scaled (k.src->v, k.src->isFloat ? lsb (k.bits) : lsb (k.bits) / lsb (k.src->bits)));
            print (k.name, s, "TPDF once: var 0.25");
            checkTpdfOnce (s);
            CHECK (ex::outputFormatFor (p, target (0, k.bits, false, "none")).dither == "none");   // "Off" is respected
        }
    }

    SECTION ("rows 5 and 6: expansion and the same word length are exact, no dither (16 -> 24, 16 -> 16 written again)")
    {
        for (int bits : { 24, 16 })
        {
            auto p = itemFor (i16, K::sample, M::render);
            if (bits == 16) p.info.container = "aiff";   // why a 16-bit file is written again at 16 bits: another container
            const auto a = target (0, bits, false);
            CHECK (ex::outputFormatFor (p, a).dither == "none");
            const auto s = errorStats (exported (p, a).v, scaled (src16.v, lsb (bits) / lsb (16)));
            print (bits == 24 ? "policy row 5: int16 -> 24" : "policy row 6: int16 -> 16, container changed", s, "exact: 0");
            checkExact (s);
        }
    }

    SECTION ("rows 7 and 8: sample-rate conversion is dithered once, with or without a word-length change")
    {
        struct Case { const char* name; fs::path file; int bits; };
        for (const auto& k : { Case { "policy row 7: int16 44.1k -> 16 48k", i16, 16 }, Case { "policy row 8a: int16 44.1k -> 24 48k", i16, 24 }, Case { "policy row 8b: int24 44.1k -> 16 48k", i24, 16 } })
        {
            const auto p = itemFor (k.file, K::sample, M::render);
            const auto a = target (48000, k.bits, false);
            CHECK (ex::outputFormatFor (p, a).dither == "tpdf");
            const auto ref = scaled (exported (p, target (48000, 32, true)).v, lsb (k.bits));
            const auto s = errorStats (exported (p, a).v, ref);
            print (k.name, s, "TPDF once: var 0.25");
            checkTpdfOnce (s);
        }
    }

    SECTION ("row 9: processed audio (a virtual sample) written as integers is dithered once")
    {
        recipe = b.neutral (i16);
        recipe.level.gainDb = -3.0;
        const auto p = itemFor (i16, K::virtualSample, M::render, rc::recipeHash (recipe));
        const auto a = target (0, 16, false);
        CHECK (ex::outputFormatFor (p, a).dither == "tpdf");
        const auto ref = scaled (exported (p, target (0, 32, true)).v, lsb (16));
        const auto s = errorStats (exported (p, a).v, ref);
        print ("policy row 9: virtual sample (gain -3 dB), int16 source -> 16", s, "TPDF once: var 0.25");
        checkTpdfOnce (s);
    }

    SECTION ("row 10: floating-point exports are never dithered")
    {
        for (const auto& file : { f32, i16 })
        {
            const auto p = itemFor (file, K::sample, M::render);
            CHECK (ex::outputFormatFor (p, target (0, 32, true)).dither == "none");
            CHECK (ex::outputFormatFor (p, target (48000, 32, true)).dither == "none");
        }
        recipe = b.neutral (i16);
        const auto v = itemFor (i16, K::virtualSample, M::render, rc::recipeHash (recipe));
        CHECK (ex::outputFormatFor (v, target (0, 32, true)).dither == "none");
        const auto p = itemFor (f32, K::sample, M::render);
        auto same = p;
        same.info.container = "aiff";
        const Wav w = exported (same, target (0, 32, true));
        const auto s = errorStats (w.v, srcF.v);
        print ("policy row 10: float32 -> float32", s, "exact: 0");
        checkExact (s);
    }

    SECTION ("row 11: two stages (render, then convert to another rate) dither once, in the last stage")
    {
        recipe = b.neutral (i16);
        recipe.level.gainDb = -3.0;
        const auto p = itemFor (i16, K::virtualSample, M::render, rc::recipeHash (recipe));
        const auto a = target (48000, 16, false);
        CHECK (ex::outputFormatFor (p, a).dither == "tpdf");
        renders = 0;
        const Wav reference = exported (p, target (48000, 32, true));   // the same two stages, not quantised
        CHECK (renders == 2);
        renders = 0;
        const Wav out = exported (p, a);
        CHECK (renders == 1);   // the first stage (float, no dither) is the cached one; only the conversion is new
        REQUIRE (out.rate == 48000);
        const auto s = errorStats (out.v, scaled (reference.v, lsb (16)));
        print ("policy row 11: virtual sample, render then 44.1k -> 48k, -> 16", s, "TPDF once: var 0.25 (twice would be 0.50)");
        checkTpdfOnce (s);
    }

    SECTION ("the sources the planner treats as not exact: float, longer than 24 bits, lossy; and channel changes")
    {
        auto p = itemFor (i16, K::sample, M::render);
        auto lossy = p; lossy.info.container = "MP3";
        CHECK (ex::outputFormatFor (lossy, target (0, 16, false)).dither == "tpdf");
        auto long32 = p; long32.info.bitDepth = 32;
        CHECK (ex::outputFormatFor (long32, target (0, 32, false)).dither == "tpdf");
        auto mono = target (0, 24, false); mono.channels = 2;   // 1 -> 2 channels: treated as new values (conservative)
        CHECK (ex::outputFormatFor (p, mono).dither == "tpdf");
        auto flac = p; flac.info.container = "flac";
        CHECK (ex::outputFormatFor (flac, target (0, 16, false)).dither == "none");
        CHECK (ex::outputFormatFor (flac, target (0, 24, false)).dither == "none");
    }
}
