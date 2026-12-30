// sv_render 0.1.0: output bytes against an independent NumPy reference, every operation against its
// analytic expectation (sample-accurate at boundaries), determinism, refusals, and the guarantee that
// sources are never written and renders go only where they are asked to.
#include "EditorTestSupport.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Encode.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <functional>
#include <set>
#include <thread>

using namespace sv::render;
using namespace svtest;
using namespace svtest::editor;
namespace rc = sv::recipe;

namespace {

constexpr const char* uuid = "4bf21da7-2d14-5401-b704-60a0eaa88772";

SourcePcm toPcm (const std::vector<std::int16_t>& s, int rate, int channels)
{
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign ((std::size_t) channels, {});
    for (std::size_t i = 0; i < s.size(); ++i) p.channels[i % (std::size_t) channels].push_back ((float) s[i] / 32768.0f);
    return p;
}

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ uuid, pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

rc::Curve curveNamed (const std::string& s)
{
    if (s == "linear") return rc::Curve::linear;
    if (s == "equal_power") return rc::Curve::equalPower;
    if (s == "exponential") return rc::Curve::exponential;
    if (s == "logarithmic") return rc::Curve::logarithmic;
    return rc::Curve::sCurve;
}

void applyPatch (rc::Recipe& r, const sv::json::Value& p)
{
    if (p["start"].isNumber()) r.region.startFrame = (std::int64_t) p["start"].asNumber();
    if (p["end"].isNumber()) r.region.endFrame = (std::int64_t) p["end"].asNumber();
    if (p["reverse"].isBool()) r.region.reverse = p["reverse"].asBool();
    auto fade = [] (const sv::json::Value& f) { return rc::Fade { (std::int64_t) f.items()[0].asNumber(), curveNamed (f.items()[1].asString()), f.items()[2].asNumber() }; };
    if (p["fade_in"].isArray()) r.envelope.fadeIn = fade (p["fade_in"]);
    if (p["fade_out"].isArray()) r.envelope.fadeOut = fade (p["fade_out"]);
    if (p["gain_db"].isNumber()) r.level.gainDb = p["gain_db"].asNumber();
    if (p["normalise_peak"].isNumber()) r.level.normalise = { rc::NormaliseMode::peak, p["normalise_peak"].asNumber(), std::nullopt };
    if (p["loop"].isArray())
    {
        r.loop.enabled = true;
        r.loop.startFrame = (std::int64_t) p["loop"].items()[0].asNumber();
        r.loop.endFrame = (std::int64_t) p["loop"].items()[1].asNumber();
        r.loop.mode = rc::LoopMode::forward;
        r.loop.crossfadeFrames = 0;
    }
}

/** The data chunk of a WAV file, decoded from the bytes (independent of the encoder). */
std::vector<double> dataSamples (const std::string& wav, int bits, bool isFloat)
{
    std::size_t at = 12;
    while (at + 8 <= wav.size())
    {
        std::uint32_t size;
        std::memcpy (&size, wav.data() + at + 4, 4);
        if (wav.compare (at, 4, "data") == 0)
        {
            std::vector<double> out;
            const int bytes = bits / 8;
            for (std::size_t i = at + 8; i + (std::size_t) bytes <= at + 8 + size; i += (std::size_t) bytes)
            {
                if (isFloat) { float f; std::memcpy (&f, wav.data() + i, 4); out.push_back (f); continue; }
                std::int64_t v = 0;
                for (int b = 0; b < bytes; ++b) v |= (std::int64_t) (unsigned char) wav[i + (std::size_t) b] << (8 * b);
                if (v & (1LL << (bits - 1))) v -= 1LL << bits;
                out.push_back ((double) v);
            }
            return out;
        }
        at += 8 + size + (size & 1);
    }
    return {};
}

struct Fixture
{
    TempDir tmp;
    fs::path library = tmp.path / "library";
    fs::path renders = tmp.path / "renders";
    Fixture() { fs::create_directories (library); fs::create_directories (renders); }
};

sv::Result<RenderedAudio> renderMem (const SourcePcm& p, const rc::Recipe& r) { return renderAudio (p, r); }

/** A file opened through C1 (sv::audio::PcmReader) and its frames read into memory (readAll). */
struct OpenedSource
{
    std::unique_ptr<sv::audio::PcmReader> reader;
    SourcePcm pcm;
};

OpenedSource openSource (const fs::path& file)
{
    auto reader = sv::audio::PcmReader::open (file);
    INFO ((reader.ok() ? std::string() : reader.error().code + ": " + reader.error().message));
    REQUIRE (reader.ok());
    OpenedSource o { std::move (reader).value(), {} };
    auto pcm = readAll (*o.reader);
    REQUIRE (pcm.ok());
    o.pcm = std::move (pcm).value();
    return o;
}

} // namespace

TEST_CASE ("render output is byte-identical to the independent NumPy reference", "[editor][render][reference]")
{
    const auto data = readJson (dataDir() / "render_reference.json");
    REQUIRE (data["cases"].items().size() >= 16);
    Fixture fx;
    FileRenderer renderer ({ fx.library });
    for (const auto& c : data["cases"].items())
    {
        const std::string name = c["name"].asString();
        INFO (name);
        const auto& sig = c["signal"].items();
        const int channels = (int) sig[1].asNumber(), rate = (int) c["rate"].asNumber();
        const auto ints = integerSignal (sig[0].asString(), (std::int64_t) sig[2].asNumber(), channels, (std::int64_t) sig[3].asNumber());
        const fs::path file = fx.library / (std::to_string (std::hash<std::string>() (name)) + ".wav");
        writeWav16 (file, ints, rate, channels);
        const auto sourceBefore = fileSha256 (file);
        const auto libraryBefore = snapshot (fx.library);

        // decode through sv_audio_io: exactly v / 32768
        auto src = openSource (file);
                const auto& pcm = src.pcm;
        REQUIRE (pcm.frames() == (std::int64_t) sig[2].asNumber());
        bool exact = true;
        for (std::size_t i = 0; i < ints.size(); ++i)
            exact &= pcm.channels[i % (std::size_t) channels][i / (std::size_t) channels] == (float) ints[i] / 32768.0f;
        REQUIRE (exact);

        rc::Recipe r = recipeFor (pcm);
        applyPatch (r, c["recipe"]);
        REQUIRE (rc::validate (r).empty());
        const int bits = (int) c["bits"].asNumber();
        const bool isFloat = c["float"].asBool();
        RenderSettings settings;
        settings.bitDepth = bits;
        settings.floatOutput = isFloat;
        CancelToken cancel;
        const auto res = renderer.render (*src.reader, r, settings, fx.renders, cancel);
        INFO ((res.ok() ? std::string() : res.error().code + ": " + res.error().message));
        REQUIRE (res.ok());
        const auto& e = c["expected"];
        CHECK (res.value().outputSha256 == e["sha256"].asString());
        CHECK (res.value().frames == (std::int64_t) e["frames"].asNumber());
        CHECK (res.value().clippedSamples == (std::int64_t) e["clipped"].asNumber());
        CHECK (res.value().overSamples == (std::int64_t) e["overs"].asNumber());
        if (e["loop"].isArray())
        {
            REQUIRE (res.value().loop.has_value());
            CHECK (res.value().loop->first == (std::int64_t) e["loop"].items()[0].asNumber());
            CHECK (res.value().loop->second == (std::int64_t) e["loop"].items()[1].asNumber());
        }
        else CHECK_FALSE (res.value().loop.has_value());

        // the file on disk is the reported bytes, and holds the expected samples
        const std::string bytes = readText (res.value().file);
        CHECK ((std::int64_t) bytes.size() == (std::int64_t) e["bytes"].asNumber());
        CHECK (sv::sha256Hex (bytes) == res.value().outputSha256);
        CHECK (res.value().file.parent_path() == fx.renders);
        CHECK (res.value().file.filename().string() == sv::contracts::renderKeyDigest (res.value().key) + ".wav");
        const auto samples = dataSamples (bytes, bits, isFloat);
        REQUIRE ((std::int64_t) samples.size() == res.value().frames * channels);
        const auto& idx = e["sample_index"].items();
        for (std::size_t k = 0; k < idx.size(); ++k)
            for (int ch = 0; ch < channels; ++ch)
                CHECK (samples[(std::size_t) (idx[k].asNumber() * channels + ch)] == e["samples"].items()[k].items()[(std::size_t) ch].asNumber());

        // an identity render of a 16-bit source reproduces its samples exactly
        if (name.rfind ("identity", 0) == 0)
            for (std::size_t i = 0; i < ints.size(); ++i) REQUIRE (samples[i] == ints[i]);

        // the source and its folder are unchanged; nothing was written next to it
        CHECK (fileSha256 (file) == sourceBefore);
        CHECK (snapshot (fx.library) == libraryBefore);
    }
    // only finished renders are in the render folder (no partial files)
    for (auto& f : fs::directory_iterator (fx.renders)) CHECK (f.path().extension() == ".wav");
}

TEST_CASE ("pcmHash reproduces the scanner's and the C1 reader's canonical PCM hash (sv-pcm-f32le/1)", "[editor][render][hash]")
{
    TempDir tmp;
    const auto ints = integerSignal ("lcg", 5000, 2, 99);
    writeWav16 (tmp.path / "a.wav", ints, 44100, 2);
    // the scanner's method (Scanner.cpp): header, then the reader's interleaved float32 blocks
    std::string err;
    auto reader = sv::audio::openFile (tmp.path / "a.wav", &err);
    REQUIRE (reader);
    sv::Xxh3Stream h;
    const std::string header = "sv-pcm-f32le/1:44100:2";
    h.update (header.data(), header.size());
    std::vector<float> block (8192 * 2);
    for (;;)
    {
        const auto got = reader->read (block.data(), 8192);
        if (got <= 0) break;
        h.update (block.data(), (std::size_t) got * 2 * sizeof (float));
    }
    auto src = openSource (tmp.path / "a.wav");
    // three independent routes to one hash: the scanner's method above, this module's pcmHash of the
    // frames read through C1, and the C1 provider's own pcmHash
    CHECK (pcmHash (src.pcm) == "xxh3-128:" + h.digest().hex());
    CHECK (src.reader->info().pcmHash == "xxh3-128:" + h.digest().hex());
}

TEST_CASE ("each operation matches its analytic expectation, sample-accurate at the boundaries", "[editor][render][analytic]")
{
    const auto ints = integerSignal ("lcg", 4000, 2, 5);
    const SourcePcm p = toPcm (ints, 44100, 2);
    auto src = [&] (int c, std::int64_t i) { return (double) p.channels[(std::size_t) c][(std::size_t) i]; };

    SECTION ("trim and crop: output frame i is source frame start + i, exactly")
    {
        auto r = recipeFor (p);
        r.region.startFrame = 123; r.region.endFrame = 3210;
        const auto out = renderMem (p, r);
        REQUIRE (out.ok());
        REQUIRE (out.value().frames() == 3087);
        for (int c = 0; c < 2; ++c)
            for (std::int64_t i = 0; i < 3087; ++i) REQUIRE (out.value().channels[(std::size_t) c][(std::size_t) i] == src (c, 123 + i));
        CHECK (out.value().channels[0].front() == src (0, 123));
        CHECK (out.value().channels[0].back() == src (0, 3209));
        // single-frame regions at both ends of the source
        r.region.startFrame = 0; r.region.endFrame = 1;
        CHECK (renderMem (p, r).value().channels[1] == std::vector<double> { src (1, 0) });
        r.region.startFrame = 3999; r.region.endFrame = 4000;
        CHECK (renderMem (p, r).value().channels[1] == std::vector<double> { src (1, 3999) });
    }
    SECTION ("reverse: output frame i is source frame end - 1 - i")
    {
        auto r = recipeFor (p);
        r.region = { 10, 2010, true, false };
        const auto out = renderMem (p, r);
        REQUIRE (out.ok());
        for (int c = 0; c < 2; ++c)
            for (std::int64_t i = 0; i < 2000; ++i) REQUIRE (out.value().channels[(std::size_t) c][(std::size_t) i] == src (c, 2009 - i));
    }
    SECTION ("fades: gains by definition, first fade-in and last fade-out frames silent, untouched frames exact")
    {
        auto r = recipeFor (p);
        r.envelope.fadeIn = { 300, rc::Curve::equalPower, std::nullopt };
        r.envelope.fadeOut = { 500, rc::Curve::exponential, 0.4 };
        const auto out = renderMem (p, r);
        REQUIRE (out.ok());
        const auto& y = out.value().channels[0];
        const double k = 5.0 * std::pow (4.0, 0.4);
        for (std::int64_t i = 0; i < 300; ++i) REQUIRE (std::abs (y[(std::size_t) i] - src (0, i) * std::sin (pi / 2 * i / 300.0)) < 1e-15);
        for (std::int64_t j = 0; j < 500; ++j)
        {
            const double g = (std::exp (k * j / 500.0) - 1) / (std::exp (k) - 1);
            REQUIRE (std::abs (y[(std::size_t) (3999 - j)] - src (0, 3999 - j) * g) < 1e-15);
        }
        CHECK (y[0] == 0.0);
        CHECK (y[3999] == 0.0);
        CHECK (y[300] == src (0, 300));
        CHECK (y[3499] == src (0, 3499));
        for (std::int64_t i = 300; i < 3500; ++i) REQUIRE (y[(std::size_t) i] == src (0, i));
    }
    SECTION ("fade-out of a reversed region equals the reverse of a fade-in")
    {
        auto a = recipeFor (p), b = recipeFor (p);
        a.envelope.fadeIn = { 777, rc::Curve::logarithmic, -0.5 };
        b.region.reverse = true;
        b.envelope.fadeOut = { 777, rc::Curve::logarithmic, -0.5 };
        auto ya = renderMem (p, a).value().channels[1];
        const auto yb = renderMem (p, b).value().channels[1];
        std::reverse (ya.begin(), ya.end());
        CHECK (ya == yb);
    }
    SECTION ("gain: x * 10^(dB/20)")
    {
        for (double db : { -96.0, -6.0206, -0.1, 0.0, 3.0, 48.0 })
        {
            auto r = recipeFor (p);
            r.level.gainDb = db;
            const auto out = renderMem (p, r);
            REQUIRE (out.ok());
            const double g = std::pow (10.0, db / 20.0);
            for (std::int64_t i = 0; i < 4000; i += 7) REQUIRE (std::abs (out.value().channels[1][(std::size_t) i] - src (1, i) * g) <= 1e-14 * std::abs (src (1, i) * g));
        }
    }
    SECTION ("peak normalisation: the output peak is the target, whatever the gain before it")
    {
        double peakSrc = 0;
        for (int c = 0; c < 2; ++c) for (std::int64_t i = 0; i < 4000; ++i) peakSrc = std::max (peakSrc, std::abs (src (c, i)));
        for (double target : { -0.3, -1.0, -12.0, 0.0 })
            for (double gain : { -40.0, 0.0, 20.0 })
            {
                auto r = recipeFor (p);
                r.level.gainDb = gain;
                r.level.normalise = { rc::NormaliseMode::peak, target, std::nullopt };
                const auto out = renderMem (p, r);
                REQUIRE (out.ok());
                double peak = 0;
                for (auto& c : out.value().channels) for (double x : c) peak = std::max (peak, std::abs (x));
                CHECK (std::abs (peak - std::pow (10.0, target / 20.0)) < 1e-15);
                CHECK (std::abs (out.value().peakBeforeNormalise - peakSrc * std::pow (10.0, gain / 20.0)) < 1e-14);
                // the waveform is the source scaled by one factor
                const double s = std::pow (10.0, target / 20.0) / peakSrc;
                for (std::int64_t i = 0; i < 4000; i += 13) REQUIRE (std::abs (out.value().channels[0][(std::size_t) i] - src (0, i) * s) < 1e-14);
            }
    }
    SECTION ("peak normalisation of digital silence stays silent")
    {
        SourcePcm z;
        z.sampleRate = 44100;
        z.channels.assign (2, std::vector<float> (1000, 0.0f));
        auto r = recipeFor (z);
        r.level.normalise = { rc::NormaliseMode::peak, -1.0, std::nullopt };
        const auto out = renderMem (z, r);
        REQUIRE (out.ok());
        CHECK (out.value().normaliseGain == 1.0);
        for (auto& c : out.value().channels) for (double x : c) REQUIRE (x == 0.0);
    }
    SECTION ("loop points and markers map through region and reverse")
    {
        auto r = recipeFor (p);
        r.region = { 1000, 3000, false, false };
        r.loop = { true, 1500, 2500, rc::LoopMode::forward, 0, rc::Curve::linear };
        CHECK (renderMem (p, r).value().loop == std::make_pair<std::int64_t, std::int64_t> (500, 1500));
        r.region.reverse = true;
        CHECK (renderMem (p, r).value().loop == std::make_pair<std::int64_t, std::int64_t> (500, 1500));
        r.loop.startFrame = 1200;
        CHECK (renderMem (p, r).value().loop == std::make_pair<std::int64_t, std::int64_t> (500, 1800));
        CHECK (sourceToOutputBoundary (r, 1000) == 2000);
        CHECK (sourceToOutputBoundary (r, 3000) == 0);
        CHECK_FALSE (sourceToOutputBoundary (r, 3001).has_value());
        for (std::int64_t o = 0; o <= 2000; ++o) REQUIRE (sourceToOutputBoundary (r, *outputToSourceBoundary (r, o)) == o);
    }
}

TEST_CASE ("renders are deterministic: same key, same bytes, across runs and threads", "[editor][render][determinism]")
{
    Fixture fx;
    const auto ints = integerSignal ("lcg", 30000, 2, 43);
    writeWav16 (fx.library / "src.wav", ints, 48000, 2);
    auto src = openSource (fx.library / "src.wav");
        rc::Recipe r = recipeFor (src.pcm);
    r.region = { 3000, 27000, true, false };
    r.envelope.fadeIn = { 2400, rc::Curve::exponential, 0.4 };
    r.envelope.fadeOut = { 4800, rc::Curve::logarithmic, 0.25 };
    r.level.gainDb = 3.5;
    r.level.normalise = { rc::NormaliseMode::peak, -1.0, std::nullopt };
    RenderSettings s;
    s.bitDepth = 24;
    std::vector<std::string> hashes;
    std::vector<std::string> keys;
    for (int run = 0; run < 3; ++run)
    {
        FileRenderer renderer ({ fx.library });
        CancelToken cancel;
        const auto res = renderer.render (*src.reader, r, s, fx.renders, cancel);
        REQUIRE (res.ok());
        hashes.push_back (res.value().outputSha256);
        keys.push_back (sv::contracts::renderKeyDigest (res.value().key));
    }
    std::string threaded[2], why[2];   // why: a failed render's error, reported with the checks below
    std::thread t0 ([&] { FileRenderer f ({ fx.library }); CancelToken c; auto x = f.render (*src.reader, r, s, fx.renders, c); if (x) threaded[0] = x.value().outputSha256; else why[0] = x.error().code + ": " + x.error().message; });
    std::thread t1 ([&] { FileRenderer f ({ fx.library }); CancelToken c; auto x = f.render (*src.reader, r, s, fx.renders, c); if (x) threaded[1] = x.value().outputSha256; else why[1] = x.error().code + ": " + x.error().message; });
    t0.join(); t1.join();
    INFO ("thread 0: " << (why[0].empty() ? "rendered" : why[0]) << "; thread 1: " << (why[1].empty() ? "rendered" : why[1]));
    CHECK (hashes[0] == hashes[1]);
    CHECK (hashes[1] == hashes[2]);
    CHECK (threaded[0] == hashes[0]);
    CHECK (threaded[1] == hashes[0]);
    CHECK (keys[0] == keys[1]);
    std::size_t files = 0;
    for (auto& f : fs::directory_iterator (fx.renders)) { ++files; CHECK (f.path().filename().string() == keys[0] + ".wav"); }
    CHECK (files == 1);

    // every key component changes the key
    const RenderKey k { "a", "b", "c", "d" };
    CHECK (sv::contracts::renderKeyDigest (RenderKey { "x", "b", "c", "d" }) != sv::contracts::renderKeyDigest (k));
    CHECK (sv::contracts::renderKeyDigest (RenderKey { "a", "x", "c", "d" }) != sv::contracts::renderKeyDigest (k));
    CHECK (sv::contracts::renderKeyDigest (RenderKey { "a", "b", "x", "d" }) != sv::contracts::renderKeyDigest (k));
    CHECK (sv::contracts::renderKeyDigest (RenderKey { "a", "b", "c", "x" }) != sv::contracts::renderKeyDigest (k));
    ResolvedSettings a { 48000, 24, false, 2, "none" }, b = a;
    b.bitDepth = 16;
    CHECK (settingsHash (a) != settingsHash (b));
    CHECK (settingsHash (a) == settingsHash (ResolvedSettings { 48000, 24, false, 2, "none" }));
}

TEST_CASE ("the renderer refuses what it cannot reproduce exactly, and writes nothing", "[editor][render][refusals]")
{
    Fixture fx;
    const auto ints = integerSignal ("ramp", 3000, 2, 101);
    writeWav16 (fx.library / "src.wav", ints, 44100, 2);
    auto src = openSource (fx.library / "src.wav");
        const rc::Recipe base = recipeFor (src.pcm);
    FileRenderer renderer ({ fx.library });
    auto attempt = [&] (const rc::Recipe& r, const RenderSettings& s = {}, const fs::path& out = {}) -> std::string
    {
        CancelToken cancel;
        const auto res = renderer.render (*src.reader, r, s, out.empty() ? fx.renders : out, cancel);
        return res.ok() ? std::string ("ok") : res.error().code;
    };
    auto with = [&] (auto&& change) { rc::Recipe r = base; change (r); return attempt (r); };

    CHECK (with ([] (rc::Recipe& r) { r.region.dcRemove = true; }) == "unsupported_stage");
    // tg.channels/1: refused by default unless sv::render::channelsByDefault (DSP-SPECIFICATIONS 2.1; held)
    const std::string channelsDefault = channelsByDefault ? "ok" : "unsupported_stage";
    CHECK (with ([] (rc::Recipe& r) { r.channels.mode = rc::ChannelMode::monoSum; }) == channelsDefault);
    CHECK (with ([] (rc::Recipe& r) { r.channels.invertPolarity = std::vector<bool> { false, true }; }) == channelsDefault);
    CHECK (with ([] (rc::Recipe& r) { r.pitch.transposeSemitones = 1; r.pitch.mode = rc::PitchMode::shift; }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.pitch.fineCents = 0.5; r.pitch.mode = rc::PitchMode::shiftFormant; }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.pitch.transposeSemitones = 1; r.engine.algorithms.resampler = "tg.sinc.kaiser/1"; }) == "unsupported_algorithm");
    CHECK (with ([] (rc::Recipe& r) { r.engine.algorithms.resampler = "tg.sinc.kaiser/1"; }) == "ok");   // not used without repitch
    CHECK (with ([] (rc::Recipe& r) { r.pitch.transposeSemitones = 1; }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.region.endFrame = 1; r.pitch.transposeSemitones = 24; }) == "empty_output");
    CHECK (with ([] (rc::Recipe& r) { r.time.mode = rc::TimeMode::ratio; r.time.ratio = 2.0; }) == "unsupported_stage");
    // stage 6: an effect type that needs a decision is refused, bypassed or not active (until the eighth
    // increment this checked stereo width, which is now rendered: DSP-SPECIFICATIONS §11)
    // (since D-69 the filter renders within its limits, SPEC-SVF-1; saturation is refused in its place)
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.sat/1", std::nullopt, rc::SaturationParams {} }); }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", true, "tg.sat/1", std::nullopt, rc::SaturationParams {} }); }) == "ok");   // bypassed
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.svf/1", std::nullopt, rc::FilterParams {} }); }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.svf/1", std::nullopt, rc::FilterParams { rc::FilterShape::lowpass, 1000, 0, 48 } }); }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", true, "tg.svf/1", std::nullopt, rc::FilterParams {} }); }) == "ok");   // bypassed
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.width/1", std::nullopt, rc::StereoWidthParams {} }); }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.width/2", std::nullopt, rc::StereoWidthParams {} }); }) == "unsupported_algorithm");
    CHECK (with ([] (rc::Recipe& r) { r.loop = { true, 100, 2000, rc::LoopMode::forward, 50, rc::Curve::linear }; }) == "ok");
    // fits in source order but not once reversed (10 output frames before the loop start)
    CHECK (with ([] (rc::Recipe& r) { r.region.reverse = true; r.loop = { true, 1000, 2990, rc::LoopMode::forward, 400, rc::Curve::linear }; }) == "loop_crossfade_no_room");
    CHECK (with ([] (rc::Recipe& r) { r.loop = { true, 100, 2000, rc::LoopMode::forward, 50, std::nullopt }; }) == "loop_crossfade_curve_missing");
    // Review 02 / E-115: a crossfade on a ping-pong loop is not defined, so it is refused; a ping-pong loop
    // without a crossfade is only loop points
    CHECK (with ([] (rc::Recipe& r) { r.loop = { true, 100, 2000, rc::LoopMode::pingPong, 50, rc::Curve::linear }; }) == "loop_crossfade_undefined");
    CHECK (with ([] (rc::Recipe& r) { r.loop = { true, 100, 2000, rc::LoopMode::pingPong, 0, std::nullopt }; }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.envelope.amp = rc::Nullable<rc::AmpEnvelope>::of ({}); }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.level.normalise = { rc::NormaliseMode::truePeak, -1.0, std::nullopt }; }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.level.normalise = { rc::NormaliseMode::truePeak, std::nullopt, std::nullopt }; }) == "normalise_target_missing");
    CHECK (with ([] (rc::Recipe& r) { r.level.normalise = { rc::NormaliseMode::loudness, -14.0, -1.0 }; }) == "unsupported_stage");
    CHECK (with ([] (rc::Recipe& r) { r.level.normalise = { rc::NormaliseMode::peak, std::nullopt, std::nullopt }; }) == "normalise_target_missing");
    CHECK (with ([] (rc::Recipe& r) { r.envelope.fadeIn.frames = 3001; }) == "fade_too_long");
    CHECK (with ([] (rc::Recipe& r) { r.envelope.fadeIn.frames = 3000; }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.region.endFrame = 3001; }) == "invalid_recipe");
    CHECK (with ([] (rc::Recipe& r) { r.engine.renderVersion = "0.9.0"; }) == "render_version_mismatch");
    CHECK (with ([] (rc::Recipe& r) { r.engine.renderVersion = "0.1.0"; }) == "ok");
    CHECK (with ([] (rc::Recipe& r) { r.source.frames = 2999; r.region.endFrame = 2999; }) == "source_mismatch");
    CHECK (with ([] (rc::Recipe& r) { r.source.audioHash = "xxh3-128:00000000000000000000000000000000"; }) == "source_changed");
    {
        rc::Recipe r = base;
        r.engine.renderVersion = "0.9.0";
        FileRenderer lenient ({ fx.library }, RenderOptions { true });
        CancelToken cancel;
        CHECK (lenient.render (*src.reader, r, {}, fx.renders, cancel).ok());
    }
    // one changed sample is a changed source
    {
        SourcePcm changed = src.pcm;
        changed.channels[1][1234] += 1.0f / 32768.0f;
        CHECK (renderAudio (changed, base).error().code == "source_changed");
    }
    // settings this renderer does not do
    RenderSettings s;
    s.sampleRate = 48000;
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.channels = 1;
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.bitDepth = 8;
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.floatOutput = true; s.bitDepth = 64;
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.ditherMode = "noise_shaped";
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.ditherMode = "tpdf"; s.floatOutput = true; s.bitDepth = 32;
    CHECK (attempt (base, s) == "unsupported_settings");
    s = {}; s.ditherMode = "tpdf";
    CHECK (attempt (base, s) == "ok");
    s = {}; s.sampleRate = 44100; s.channels = 2;
    CHECK (attempt (base, s) == "ok");
    // where it will not write
    CHECK (attempt (base, {}, fx.library) == "output_in_library");
    CHECK (attempt (base, {}, fx.library / "sub") == "output_directory_missing");
    fs::create_directories (fx.library / "sub");
    CHECK (attempt (base, {}, fx.library / "sub") == "output_in_library");
    FileRenderer unprotected;
    {
        CancelToken cancel;
        const auto res = unprotected.render (*src.reader, base, {}, fx.library, cancel);
        CHECK (res.error().code == "output_next_to_source");
    }
    // a cancelled render leaves nothing behind
    {
        const fs::path clean = fx.tmp.path / "clean";
        fs::create_directories (clean);
        CancelToken cancel;
        cancel.cancel();
        const auto res = renderer.render (*src.reader, base, {}, clean, cancel);
        CHECK (res.error().code == "cancelled");
        CHECK (fs::is_empty (clean));
    }
    // the library holds only the source, unchanged
    CHECK (std::distance (fs::recursive_directory_iterator (fx.library), fs::recursive_directory_iterator()) == 2);   // src.wav and sub/
}

namespace {
/** A C1 source that records the reads it serves (to show the renderer reads only the region). */
class SpySource : public sv::contracts::PcmSource
{
public:
    explicit SpySource (const MemoryPcmSource& inner) : in (inner) {}
    const PcmInfo& info() const override { return in.info(); }
    sv::Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override
    {
        reads.push_back ({ start, count });
        return in.read (start, count, channels);
    }
    std::string sourceFileUtf8() const override { return in.sourceFileUtf8(); }
    mutable std::vector<std::pair<std::int64_t, std::int64_t>> reads;
private:
    const MemoryPcmSource& in;
};
} // namespace

TEST_CASE ("render/1.1: a C1 source is verified by its info and only the region is read", "[editor][render][contracts]")
{
    const auto ints = integerSignal ("lcg", 12000, 2, 31);
    const MemoryPcmSource mem (toPcm (ints, 44100, 2));
    SpySource spy (mem);
    auto r = recipeFor (mem.pcm());
    r.region = { 3000, 7000, true, false };
    r.envelope.fadeOut = { 500, rc::Curve::sCurve, std::nullopt };
    Fixture fx;
    FileRenderer f;
    CancelToken cancel;
    const auto viaSpy = f.render (spy, r, {}, fx.renders, cancel);
    REQUIRE (viaSpy.ok());
    REQUIRE (spy.reads.size() == 1);
    CHECK (spy.reads[0] == std::make_pair<std::int64_t, std::int64_t> (3000, 4000));
    // the same bytes as the in-memory core, which hashes and copies the whole source itself
    const auto core = renderAudio (mem.pcm(), r);
    REQUIRE (core.ok());
    ResolvedSettings rs { 44100, 24, false, 2, "none" };
    const auto bytes = encodeWav (*core, rs, nullptr, ditherSeed (viaSpy->key));
    CHECK (sv::sha256Hex (std::string_view ((const char*) bytes.data(), bytes.size())) == viaSpy->outputSha256);
    // key fields as the contract states them
    CHECK (viaSpy->key.sourcePcmHash == mem.info().pcmHash);
    CHECK (viaSpy->key.recipeHash == rc::recipeHash (r));
    CHECK (viaSpy->key.rendererVersion == std::string (rendererVersion));
    CHECK (viaSpy->file.filename().string() == sv::contracts::renderKeyDigest (viaSpy->key) + ".wav");
    // the format is resolved (lower case) before hashing: "WAV" and "wav" are one render; others are refused
    RenderSettings upper;
    upper.format = "WAV";
    const auto viaUpper = f.render (spy, r, upper, fx.renders, cancel);
    REQUIRE (viaUpper.ok());
    CHECK (viaUpper->key == viaSpy->key);
    CHECK (viaUpper->outputSha256 == viaSpy->outputSha256);
    RenderSettings flac;
    flac.format = "flac";
    CHECK (f.render (spy, r, flac, fx.renders, cancel).error().code == "unsupported_settings");
    // a hash that does not match the recipe is refused without reading
    spy.reads.clear();
    auto other = r;
    other.source.audioHash = "xxh3-128:00000000000000000000000000000000";
    CHECK (f.render (spy, other, {}, fx.renders, cancel).error().code == "source_changed");
    CHECK (spy.reads.empty());
}

TEST_CASE ("convert(): exact word length and conversion-only key; conversions not offered are refused", "[editor][render][contracts]")
{
    Fixture fx;
    const auto ints = integerSignal ("lcg", 9000, 2, 77);
    writeWav16 (fx.library / "orig.wav", ints, 48000, 2);
    const auto before = fileSha256 (fx.library / "orig.wav");
    auto src = openSource (fx.library / "orig.wav");
    FileRenderer f ({ fx.library });
    CancelToken cancel;
    RenderSettings s16;
    s16.bitDepth = 16;
    const auto c16 = f.convert (*src.reader, s16, fx.renders, cancel);
    INFO ((c16.ok() ? std::string() : c16.error().code + ": " + c16.error().message));
    REQUIRE (c16.ok());
    // 16 bits to 16 bits reproduces the source's samples exactly; to 24 bits they are scaled by 256
    const auto bytes16 = readText (c16->file);
    const auto samples16 = dataSamples (bytes16, 16, false);
    REQUIRE (samples16.size() == ints.size());
    for (std::size_t i = 0; i < ints.size(); ++i) REQUIRE (samples16[i] == ints[i]);
    RenderSettings s24;
    const auto c24 = f.convert (*src.reader, s24, fx.renders, cancel);
    REQUIRE (c24.ok());
    const auto samples24 = dataSamples (readText (c24->file), 24, false);
    for (std::size_t i = 0; i < ints.size(); ++i) REQUIRE (samples24[i] == 256.0 * ints[i]);
    // the conversion-only key
    CHECK (c16->key.sourcePcmHash == src.reader->info().pcmHash);
    CHECK (c16->key.recipeHash == std::string (sv::contracts::conversionOnlyRecipeHash));
    CHECK (c16->file.filename().string() == sv::contracts::renderKeyDigest (c16->key) + ".wav");
    CHECK (c16->frames == 9000);
    CHECK_FALSE (c16->loop.has_value());
    CHECK (sv::sha256Hex (bytes16) == c16->outputSha256);
    // deterministic, also with dither (seeded from the conversion key)
    RenderSettings dither = s16;
    dither.ditherMode = "tpdf";
    const auto d1 = f.convert (*src.reader, dither, fx.renders, cancel), d2 = f.convert (*src.reader, dither, fx.renders, cancel);
    REQUIRE ((d1.ok() && d2.ok()));
    CHECK (d1->outputSha256 == d2->outputSha256);
    CHECK (d1->key != c16->key);
    // "as rendered" and the explicit equal values are the same conversion
    RenderSettings explicitSame = s16;
    explicitSame.sampleRate = 48000;
    explicitSame.channels = 2;
    CHECK (f.convert (*src.reader, explicitSame, fx.renders, cancel)->key == c16->key);
    // Until the seventh increment every rate or channel change was refused here. DSP-SPECIFICATIONS §9:
    // 48 -> 44.1 kHz is now converted (measured in test_convert.cpp); a rate outside the export rates and
    // other formats are still refused. A channel change C -> 1 is refused by default unless
    // channelsByDefault (tg.channels/1, §2.1; held).
    RenderSettings src44 = s16, src22 = s16, mono = s16, aiff = s16;
    src44.sampleRate = 44100;
    src22.sampleRate = 22050;
    mono.channels = 1;
    aiff.format = "aiff";
    const auto c44 = f.convert (*src.reader, src44, fx.renders, cancel);
    REQUIRE (c44.ok());
    CHECK (c44->frames == 8269);   // round-half-even(9000 x 44100 / 48000 = 8268.75)
    CHECK (f.convert (*src.reader, src22, fx.renders, cancel).error().code == "unsupported_settings");
    const auto cMono = f.convert (*src.reader, mono, fx.renders, cancel);
    if (channelsByDefault)
    {
        REQUIRE (cMono.ok());
        CHECK (cMono->key != c16->key);
    }
    else
        CHECK (cMono.error().code == "unsupported_settings");
    CHECK (f.convert (*src.reader, aiff, fx.renders, cancel).error().code == "unsupported_settings");
    // write guards and cancellation as render()
    CHECK (f.convert (*src.reader, s16, fx.library, cancel).error().code == "output_in_library");
    FileRenderer unprotected;
    CHECK (unprotected.convert (*src.reader, s16, fx.library, cancel).error().code == "output_next_to_source");
    const fs::path clean = fx.tmp.path / "clean";
    fs::create_directories (clean);
    CancelToken stop;
    stop.cancel();
    CHECK (f.convert (*src.reader, s16, clean, stop).error().code == "cancelled");
    CHECK (fs::is_empty (clean));
    CHECK (fileSha256 (fx.library / "orig.wav") == before);
}

namespace {
/** A C1 source whose reads always fail: keyFor() must not need them; render() reports the failure. */
class UnreadableSource : public sv::contracts::PcmSource
{
public:
    explicit UnreadableSource (const MemoryPcmSource& inner) : in (inner) {}
    const PcmInfo& info() const override { return in.info(); }
    sv::Result<std::int64_t> read (std::int64_t, std::int64_t, float* const*) const override
    { return sv::Error { "source_unreadable", "test: the file went away" }; }
    std::string sourceFileUtf8() const override { return {}; }
private:
    const MemoryPcmSource& in;
};
} // namespace

TEST_CASE ("render/1.2: keyFor and conversionKeyFor give the render's key and raise its errors, without reading", "[editor][render][contracts][keys]")
{
    const auto ints = integerSignal ("lcg", 6000, 2, 53);
    const MemoryPcmSource mem (toPcm (ints, 44100, 2));
    SpySource spy (mem);
    const rc::Recipe base = recipeFor (mem.pcm());
    Fixture fx;
    FileRenderer f;
    CancelToken cancel;

    // ---- keyFor against render(): the same key when both succeed, the same error (code and message) when not
    struct Case { std::string name; std::function<void (rc::Recipe&)> recipe; std::function<void (RenderSettings&)> settings; std::string expect; };
    const auto none = [] (rc::Recipe&) {};
    const auto keep = [] (RenderSettings&) {};
    const std::vector<Case> cases = {
        { "neutral", none, keep, "ok" },
        { "region, reverse, fades, 16-bit TPDF", [] (rc::Recipe& r) { r.region = { 500, 5000, true, false }; r.envelope.fadeIn = { 300, rc::Curve::linear, std::nullopt }; },
          [] (RenderSettings& s) { s.bitDepth = 16; s.ditherMode = "tpdf"; }, "ok" },
        { "repitch, float", [] (rc::Recipe& r) { r.pitch.transposeSemitones = -3; r.pitch.fineCents = 12; }, [] (RenderSettings& s) { s.floatOutput = true; s.bitDepth = 32; }, "ok" },
        { "\"WAV\" and explicit rate and channels", none, [] (RenderSettings& s) { s.format = "WAV"; s.sampleRate = 44100; s.channels = 2; }, "ok" },
        { "invalid recipe (two problems)", [] (rc::Recipe& r) { r.region.endFrame = 7000; r.level.gainDb = 99; }, keep, "invalid_recipe" },
        { "render version", [] (rc::Recipe& r) { r.engine.renderVersion = "9.0.0"; }, keep, "render_version_mismatch" },
        { "time stretch", [] (rc::Recipe& r) { r.time.mode = rc::TimeMode::ratio; r.time.ratio = 2.0; }, keep, "unsupported_stage" },
        { "unreviewed DC removal", [] (rc::Recipe& r) { r.region.dcRemove = true; }, keep, "unsupported_stage" },
        { "source frames", [] (rc::Recipe& r) { r.source.frames = 5999; r.region.endFrame = 5999; }, keep, "source_mismatch" },
        { "source hash", [] (rc::Recipe& r) { r.source.audioHash = "xxh3-128:00000000000000000000000000000000"; }, keep, "source_changed" },
        { "source error before settings error", [] (rc::Recipe& r) { r.source.audioHash = "xxh3-128:00000000000000000000000000000000"; },
          [] (RenderSettings& s) { s.format = "flac"; }, "source_changed" },
        { "sample-rate conversion", none, [] (RenderSettings& s) { s.sampleRate = 48000; }, "unsupported_settings" },
        { "channel conversion", none, [] (RenderSettings& s) { s.channels = 1; }, "unsupported_settings" },
        { "bit depth", none, [] (RenderSettings& s) { s.bitDepth = 20; }, "unsupported_settings" },
        { "dither", none, [] (RenderSettings& s) { s.ditherMode = "rpdf"; }, "unsupported_settings" },
        { "dither on float", none, [] (RenderSettings& s) { s.floatOutput = true; s.bitDepth = 32; s.ditherMode = "tpdf"; }, "unsupported_settings" },
        { "format", none, [] (RenderSettings& s) { s.format = "flac"; }, "unsupported_settings" },
    };
    for (const auto& c : cases)
    {
        rc::Recipe r = base;
        c.recipe (r);
        RenderSettings s;
        c.settings (s);
        INFO (c.name);
        spy.reads.clear();
        const auto key = f.keyFor (spy.info(), r, s);
        CHECK (spy.reads.empty());   // keyFor reads no audio
        const auto res = f.render (spy, r, s, fx.renders, cancel);
        CHECK ((res.ok() ? std::string ("ok") : res.error().code) == c.expect);
        CHECK (key.ok() == res.ok());
        if (key.ok() && res.ok())
        {
            CHECK (*key == res->key);
            CHECK (res->file.filename().string() == sv::contracts::renderKeyDigest (*key) + ".wav");
        }
        else if (! key.ok() && ! res.ok())
        {
            CHECK (key.error().code == res.error().code);
            CHECK (key.error().message == res.error().message);
        }
    }

    // ---- the source is checked by its info only: a source that cannot be read still has a key
    const UnreadableSource gone (mem);
    const auto goneKey = f.keyFor (gone.info(), base, {});
    REQUIRE (goneKey.ok());
    CHECK (*goneKey == *f.keyFor (mem.info(), base, {}));
    CHECK (f.render (gone, base, {}, fx.renders, cancel).error().code == "source_unreadable");

    // ---- conversionKeyFor against convert()
    // (seventh increment: rate changes between the export rates and, with proposed methods, C -> 1 and
    // 1 -> 2 channel changes are converted, DSP-SPECIFICATIONS §9)
    RenderOptions proposedOptions;
    proposedOptions.enableProposedMethods = true;
    FileRenderer withProposed ({}, proposedOptions);
    struct Conv { std::string name; std::function<void (RenderSettings&)> settings; std::string expect; bool proposed = false; };
    const std::vector<Conv> conversions = {
        { "24-bit", keep, "ok" },
        { "16-bit TPDF", [] (RenderSettings& s) { s.bitDepth = 16; s.ditherMode = "tpdf"; }, "ok" },
        { "float", [] (RenderSettings& s) { s.floatOutput = true; s.bitDepth = 32; }, "ok" },
        { "explicit rate and channels", [] (RenderSettings& s) { s.sampleRate = 44100; s.channels = 2; s.format = "Wav"; }, "ok" },
        { "44.1 -> 48 kHz", [] (RenderSettings& s) { s.sampleRate = 48000; }, "ok" },
        { "44.1 -> 96 kHz, 16-bit TPDF", [] (RenderSettings& s) { s.sampleRate = 96000; s.bitDepth = 16; s.ditherMode = "tpdf"; }, "ok" },
        { "44.1 -> 22.05 kHz", [] (RenderSettings& s) { s.sampleRate = 22050; }, "unsupported_settings" },
        { "non-integer rate", [] (RenderSettings& s) { s.sampleRate = 48000.5; }, "unsupported_settings" },
        { "channel conversion, default path (2.1: ok only if channelsByDefault)", [] (RenderSettings& s) { s.channels = 1; }, channelsByDefault ? "ok" : "unsupported_settings" },
        { "2 -> 1 channels, proposed", [] (RenderSettings& s) { s.channels = 1; }, "ok", true },
        { "2 -> 1 channels and 44.1 -> 48 kHz, proposed", [] (RenderSettings& s) { s.channels = 1; s.sampleRate = 48000; }, "ok", true },
        { "2 -> 3 channels, proposed", [] (RenderSettings& s) { s.channels = 3; }, "unsupported_settings", true },
        { "rate error before channel error", [] (RenderSettings& s) { s.channels = 3; s.sampleRate = 22050; }, "unsupported_settings", true },
        { "format", [] (RenderSettings& s) { s.format = "aiff"; }, "unsupported_settings" },
        { "bit depth", [] (RenderSettings& s) { s.bitDepth = 8; }, "unsupported_settings" },
        { "bit depth after a rate change", [] (RenderSettings& s) { s.sampleRate = 96000; s.bitDepth = 8; }, "unsupported_settings" },
    };
    for (const auto& c : conversions)
    {
        RenderSettings s;
        c.settings (s);
        INFO ("conversion: " << c.name);
        spy.reads.clear();
        FileRenderer& renderer = c.proposed ? withProposed : f;
        const auto key = renderer.conversionKeyFor (spy.info(), s);
        CHECK (spy.reads.empty());
        const auto res = renderer.convert (spy, s, fx.renders, cancel);
        CHECK ((res.ok() ? std::string ("ok") : res.error().code) == c.expect);
        CHECK (key.ok() == res.ok());
        if (key.ok() && res.ok()) CHECK (*key == res->key);
        else if (! key.ok() && ! res.ok())
        {
            CHECK (key.error().code == res.error().code);
            CHECK (key.error().message == res.error().message);
        }
    }
    // an implausible source format is refused by both
    PcmInfo odd = mem.info();
    odd.sampleRate = 44100.5;
    CHECK (f.conversionKeyFor (odd, {}).error().code == "source_unreadable");
    odd.sampleRate = 0;
    CHECK (f.conversionKeyFor (odd, {}).error().code == "source_unreadable");

    // nothing else was written: one file per distinct successful key, no temporary files
    std::set<std::string> names;
    for (const auto& e : fs::directory_iterator (fx.renders)) names.insert (e.path().filename().string());
    for (const auto& n : names) CHECK (n.front() != '.');
}

TEST_CASE ("dither default: integer output of material already exact at the word length is a bit-perfect copy (Review 02)", "[editor][render][dither]")
{
    RenderedAudio a;
    a.sampleRate = 44100;
    a.channels = { { 0.0, 0.5, -1.0, 32767.0 / 32768.0, -12345.0 / 32768.0 } };
    CHECK (exactAtWordLength (a, 16));
    CHECK (exactAtWordLength (a, 24));             // a 16-bit step is also a 24-bit step
    a.channels[0].push_back (1.0 / 65536.0);       // half a 16-bit step
    CHECK_FALSE (exactAtWordLength (a, 16));
    CHECK (exactAtWordLength (a, 24));
    a.channels[0].push_back (1.0);                 // +1.0 is outside the integer range
    CHECK_FALSE (exactAtWordLength (a, 24));
    // the renderer still does exactly what its settings ask (no key's bytes depend on this check)
    RenderedAudio b;
    b.sampleRate = 44100;
    b.channels = { std::vector<double> (1000, 0.25) };   // exact 16-bit steps; TPDF moves about a quarter of them by one step
    ResolvedSettings none { 44100, 16, false, 1, "none" }, tpdf { 44100, 16, false, 1, "tpdf" };
    CHECK (encodeWav (b, none) != encodeWav (b, tpdf, nullptr, 12345));
}

TEST_CASE ("a fade longer than the sound in plain words: seconds, not frames, and never the same number twice; the technical text stays", "[editor][render][words]")
{
    rc::Recipe r = rc::makeNeutral ({ "018f8e5a-1c2b-7d3e-8f40-123456789abc", "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 249166 });
    auto only = [] (const rc::Recipe& x) { const auto e = checkRenderable (x); REQUIRE (e.size() == 1); return e[0]; };
    r.pitch.transposeSemitones = 12;                               // 249166 frames become 124583
    r.envelope.fadeOut.frames = 249135;
    CHECK (inPlainWords (only (r), r) == "The fade out (5.65 s) is longer than the sound (2.83 s).");
    CHECK (only (r).message.rfind ("fade_out.frames (249135) is longer than the output (", 0) == 0);
    r.envelope.fadeOut.frames = 0;
    r.envelope.fadeIn.frames = 124593;                             // ten frames more: 2.82524 and 2.82501 s
    CHECK (inPlainWords (only (r), r) == "The fade in (2.8252 s) is longer than the sound (2.8250 s).");
    r.envelope.fadeIn.frames = 0;
    r.pitch.mode = rc::PitchMode::shift;                           // no plainer text yet: its own
    CHECK (inPlainWords (only (r), r) == only (r).message);
}
