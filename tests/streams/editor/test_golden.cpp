// Cross-platform render identity (reviewer's request, 2 December 2026). Renders fixed cases from
// integer sources (identical on every platform) and compares their SHA-256 with the hashes recorded
// on Linux x86-64 (data/render_golden.json). Every hash is printed in a per-case table with the
// platform and compiler, to standard output; the tag [print-on-pass] becomes a ctest label, so CI
// prints the table when the test passes too, and the CI matrix logs show identity or the measured
// difference:
//  - every case must be identical everywhere: a difference FAILS. That includes the two cases that
//    repitch with r8brain, whose filter design calls the C library's sin/cos/exp: the first matrix run
//    with the table (PR #5, run 46805947452) gave all 8 identical on linux-x86_64, macos-arm64 and
//    windows-x86_64, so a difference after a C library or compiler change is to be investigated, not
//    only reported (lead decision, sixth increment). The table still marks those two cases.
// render/1.2: for every case the key FileRenderer::keyFor() gives before rendering must equal the key of
// the render (column "keyFor").
// A case missing from the recording is an error (missing data is never a pass). To record on a new
// build, set SV_WRITE_GOLDEN=<path> and review the written file before committing it.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>

using namespace sv::render;
namespace rc = sv::recipe;

// The render-key digest (contract render/1.2, sv-render-key/1).
#define KEY_DIGEST(key) sv::contracts::renderKeyDigest (key)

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

std::string compiler()
{
    std::ostringstream o;
#if defined(__clang__)
#if defined(__apple_build_version__)
    o << "apple-clang ";
#else
    o << "clang ";
#endif
    o << __clang_major__ << "." << __clang_minor__ << "." << __clang_patchlevel__;
#elif defined(__GNUC__)
    o << "gcc " << __GNUC__ << "." << __GNUC_MINOR__ << "." << __GNUC_PATCHLEVEL__;
#elif defined(_MSC_VER)
    o << "msvc " << _MSC_FULL_VER;
#else
    o << "unknown compiler";
#endif
    return o.str();
}

struct Case
{
    std::string name;
    bool libmDependent;
    std::function<void (rc::Recipe&, RenderSettings&)> setup;
    bool proposed = false;
};

} // namespace

TEST_CASE ("golden render hashes: identical across platforms where the arithmetic is deterministic", "[editor][render][golden][print-on-pass]")
{
    const auto ints = svtest::editor::integerSignal ("lcg", 30000, 2, 101);
    SourcePcm pcm;
    pcm.sampleRate = 44100;
    pcm.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) pcm.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    const MemoryPcmSource src (pcm);
    const auto base = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (pcm), 44100, 2, 30000 });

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
    // Per-case table (Markdown), printed to standard output whether the test passes or fails.
    std::ostringstream table;
    table << "\ngolden render hashes on " << platform() << " (" << compiler() << "); recording from "
          << (golden["recorded_on"].isString() ? golden["recorded_on"].asString() : std::string ("NONE")) << "\n"
          << "| case | arithmetic | render SHA-256 | render | render-key digest | key | keyFor |\n"
          << "|---|---|---|---|---|---|---|\n";
    int compared = 0, identical = 0, keysIdentical = 0, keysBefore = 0;
    for (const auto& c : cases)
    {
        rc::Recipe r = base;
        RenderSettings s;
        c.setup (r, s);
        RenderOptions o;
        o.enableProposedMethods = c.proposed;
        FileRenderer f ({}, o);
        const auto before = f.keyFor (src.info(), r, s);   // render/1.2: no audio read, nothing written
        CancelToken cancel;
        const auto res = f.render (src, r, s, tmp.path, cancel);
        INFO (c.name << (res.ok() ? std::string() : ": " + res.error().message));
        REQUIRE (res.ok());
        REQUIRE (before.ok());
        CHECK (*before == res.value().key);
        const std::string keyForVerdict = *before == res.value().key ? "equal" : "DIFFERS";
        if (keyForVerdict == "equal") ++keysBefore;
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
        else verdict = c.libmDependent ? "DIFFERS (r8brain uses the C library: investigate)" : "DIFFERS";
        const auto& wantKey = golden["cases"][c.name]["key_digest"];
        const std::string keyVerdict = ! wantKey.isString() ? "NO RECORDING" : wantKey.asString() == keyDigest ? "identical" : "DIFFERS";
        table << "| " << c.name << " | " << (c.libmDependent ? "r8brain (C library)" : "deterministic") << " | " << hash
              << " | " << verdict << " | " << keyDigest << " | " << keyVerdict << " | " << keyForVerdict << " |\n";
        if (verdict == "identical") ++identical;
        if (keyVerdict == "identical") ++keysIdentical;
        if (! writeTo)
        {
            CHECK (want.isString());   // missing data is an error, never a pass
            if (want.isString()) CHECK (want.asString() == hash);   // every case, the repitch ones included
            // the key is text hashing only (no audio arithmetic): identical on every platform
            CHECK (wantKey.isString());
            if (wantKey.isString()) CHECK (wantKey.asString() == keyDigest);
            ++compared;
        }
    }
    table << "platform " << platform() << ": " << identical << " of " << cases.size() << " renders and " << keysIdentical << " of "
          << cases.size() << " render keys identical to the recording; " << keysBefore << " of " << cases.size()
          << " keys given before rendering (keyFor) equal to the render's\n";
    std::cout << table.str() << std::flush;
    if (writeTo)
    {
        record.set ("cases", recorded);
        std::ofstream (writeTo) << sv::json::write (record) << "\n";
        WARN ("wrote " << writeTo << ": review before committing");
    }
    else CHECK (compared == (int) cases.size());
}
