// Cross-platform render identity (reviewer's request, 2 December 2026). Renders fixed cases from
// integer sources (identical on every platform) and compares their SHA-256 with the hashes recorded
// on Linux x86-64 (data/render_golden.json). Every hash is printed with the platform, so the CI matrix
// logs show identity or the measured difference:
//  - cases made with deterministic arithmetic only must be identical everywhere: a difference FAILS;
//  - cases that repitch use r8brain, whose filter design calls the C library's sin/cos/exp: a
//    difference from the Linux recording is reported, as documented, not failed.
// A case missing from the recording is an error (missing data is never a pass). To record on a new
// build, set SV_WRITE_GOLDEN=<path> and review the written file before committing it.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <functional>

using namespace sv::render;
namespace rc = sv::recipe;

// The render-key digest: renderKeyDigest (contract render/1.1) once the contracts are adopted.
#define KEY_DIGEST(key) (key).digest()

namespace {

std::string platform()
{
    std::string os =
#if defined(__APPLE__)
        "macos";
#elif defined(_WIN32)
        "windows";
#elif defined(__linux__)
        "linux";
#else
        "other";
#endif
    std::string cpu =
#if defined(__aarch64__) || defined(_M_ARM64)
        "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
        "x86_64";
#else
        "other";
#endif
    return os + "-" + cpu;
}

struct Case
{
    std::string name;
    bool libmDependent;
    std::function<void (rc::Recipe&, RenderSettings&)> setup;
    bool proposed = false;
};

} // namespace

TEST_CASE ("golden render hashes: identical across platforms where the arithmetic is deterministic", "[editor][render][golden]")
{
    const auto ints = svtest::editor::integerSignal ("lcg", 30000, 2, 101);
    SourcePcm pcm;
    pcm.sampleRate = 44100;
    pcm.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) pcm.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    const MemoryPcmSource src (pcm);
    const auto base = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmAudioHash (pcm), 44100, 2, 30000 });

    const std::vector<Case> cases = {
        { "neutral, 24-bit", false, [] (rc::Recipe&, RenderSettings&) {} },
        { "region, reverse, fades, gain, peak normalise, 24-bit", false, [] (rc::Recipe& r, RenderSettings&)
          { r.region = { 1000, 28000, true, false }; r.envelope.fadeIn = { 2000, rc::Curve::exponential, 0.4 };
            r.envelope.fadeOut = { 3000, rc::Curve::logarithmic, -0.5 }; r.level.gainDb = -4.5; r.level.normalise = { rc::NormaliseMode::peak, -0.3, std::nullopt }; } },
        { "true-peak normalise -1 dBTP, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.level.normalise = { rc::NormaliseMode::truePeak, -1.0, std::nullopt }; } },
        { "TPDF dither, 16-bit, -30 dB", false, [] (rc::Recipe& r, RenderSettings& s) { r.level.gainDb = -30; s.bitDepth = 16; s.ditherMode = "tpdf"; } },
        { "loop crossfade, equal power, float", false, [] (rc::Recipe& r, RenderSettings& s)
          { r.loop = { true, 5000, 25000, rc::LoopMode::forward, 3000, rc::Curve::equalPower }; s.floatOutput = true; s.bitDepth = 32; } },
        { "proposed: DC removal and mid, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.region.dcRemove = true; r.channels.mode = rc::ChannelMode::mid; }, true },
        { "repitch +7 st, 24-bit", true, [] (rc::Recipe& r, RenderSettings&) { r.pitch.transposeSemitones = 7; } },
        { "repitch -5 st 37 ct, reverse, loop crossfade, float", true, [] (rc::Recipe& r, RenderSettings& s)
          { r.pitch.transposeSemitones = -5; r.pitch.fineCents = 37; r.region.reverse = true;
            r.loop = { true, 6000, 24000, rc::LoopMode::forward, 1500, rc::Curve::linear }; s.floatOutput = true; s.bitDepth = 32; } },
    };

    const auto goldenPath = svtest::editor::dataDir() / "render_golden.json";
    sv::json::Value golden;
    if (std::filesystem::exists (goldenPath)) golden = svtest::editor::readJson (goldenPath);
    const char* writeTo = std::getenv ("SV_WRITE_GOLDEN");
    sv::json::Value record = sv::json::Value::object();
    record.set ("recorded_on", platform());
    sv::json::Value recorded = sv::json::Value::object();

    svtest::TempDir tmp;
    std::string log = "golden render hashes on " + platform() + ":\n";
    int compared = 0;
    for (const auto& c : cases)
    {
        rc::Recipe r = base;
        RenderSettings s;
        c.setup (r, s);
        RenderOptions o;
        o.enableProposedMethods = c.proposed;
        FileRenderer f ({}, o);
        CancelToken cancel;
        const auto res = f.render (src, r, s, tmp.path, cancel);
        INFO (c.name << (res.ok() ? std::string() : ": " + res.error().message));
        REQUIRE (res.ok());
        const std::string& hash = res.value().outputSha256;
        const std::string keyDigest = KEY_DIGEST (res.value().key);
        sv::json::Value entry = sv::json::Value::object();
        entry.set ("sha256", hash);
        entry.set ("key_digest", keyDigest);
        entry.set ("libm_dependent", c.libmDependent);
        recorded.set (c.name, entry);
        const auto& want = golden["cases"][c.name]["sha256"];
        std::string verdict;
        if (! want.isString()) verdict = "NO RECORDING";
        else if (want.asString() == hash) verdict = "identical";
        else verdict = c.libmDependent ? "DIFFERS (expected: r8brain uses the C library)" : "DIFFERS";
        const auto& wantKey = golden["cases"][c.name]["key_digest"];
        const std::string keyVerdict = ! wantKey.isString() ? "NO RECORDING" : wantKey.asString() == keyDigest ? "identical" : "DIFFERS";
        log += "  " + c.name + ": " + hash + " " + verdict + "; key " + keyDigest + " " + keyVerdict + "\n";
        if (! writeTo)
        {
            CHECK (want.isString());   // missing data is an error, never a pass
            if (want.isString() && ! c.libmDependent) CHECK (want.asString() == hash);
            if (want.isString() && c.libmDependent && golden["recorded_on"].asString() == platform()) CHECK (want.asString() == hash);
            // the key is text hashing only (no audio arithmetic): identical on every platform
            CHECK (wantKey.isString());
            if (wantKey.isString()) CHECK (wantKey.asString() == keyDigest);
            ++compared;
        }
    }
    WARN (log);
    if (writeTo)
    {
        record.set ("cases", recorded);
        std::ofstream (writeTo) << sv::json::write (record) << "\n";
        WARN ("wrote " << writeTo << ": review before committing");
    }
    else CHECK (compared == (int) cases.size());
}
