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
// render/1.2: for every case the key FileRenderer::keyFor() (conversionKeyFor() for the conversion
// cases, seventh increment) gives before rendering must equal the key of the render (column "keyFor").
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

/** A conversion-only render (convert(), DSP-SPECIFICATIONS §9) of one of the test's sources. */
struct Conversion
{
    std::string name;
    bool libmDependent;   // a sample-rate change: r8brain
    int sourceRate;
    int sourceChannels;
    std::function<void (RenderSettings&)> setup;
    bool proposed = false;
};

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
        { "proposed: loudness -20 LUFS, ceiling -1 dBTP, 24-bit", false, [] (rc::Recipe& r, RenderSettings&) { r.level.normalise = { rc::NormaliseMode::loudness, -20.0, -1.0 }; }, true },
        { "eq: low shelf 80 Hz +4 dB, peak 1 kHz -6 dB Q 2, high pass 30 Hz, 24-bit", false, [] (rc::Recipe& r, RenderSettings&)
          { r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt,
                                   rc::EqParams { std::nullopt, { { rc::EqBandKind::lowShelf, 80.0, 4.0, 0.7 }, { rc::EqBandKind::peak, 1000.0, -6.0, 2.0 },
                                                                  { rc::EqBandKind::highpass, 30.0, 0.0, 0.707 } } } }); } },
        { "stereo width 1.6, then eq high shelf 8 kHz -3 dB, float", false, [] (rc::Recipe& r, RenderSettings& s)
          { r.effects.push_back ({ "11111111-2222-4333-8444-555555555555", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 1.6, std::nullopt } });
            r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt,
                                   rc::EqParams { rc::EqPhase::minimum, { { rc::EqBandKind::highShelf, 8000.0, -3.0, 0.707 } } } });
            s.floatOutput = true; s.bitDepth = 32; } },
        // the vintage sampler (tg.vintage/1, DSP-SPECIFICATIONS §12; added 15 December): DetMath, the cookbook biquads,
        // nearbyint and integer arithmetic only, so no C library dependence
        { "vintage: MPC60 style, drive 0.3, mix 0.7, 24-bit", false, [] (rc::Recipe& r, RenderSettings&)
          { r.effects.push_back ({ "2c8f3b51-4d66-5e7f-9a01-b2c3d4e5f6a7", false, "tg.vintage/1", std::nullopt,
                                   rc::VintageSamplerParams { rc::SamplerMachine::mpc60, 0.3, 0.7 } }); } },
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
    // One row: recording, verdicts, checks. `before` is the key given before rendering (render/1.2).
    auto account = [&] (const std::string& name, bool libmDependent, const sv::Result<RenderResult>& res, const sv::Result<RenderKey>& before)
    {
        INFO (name << (res.ok() ? std::string() : ": " + res.error().message));
        REQUIRE (res.ok());
        REQUIRE (before.ok());
        CHECK (*before == res.value().key);
        const std::string keyForVerdict = *before == res.value().key ? "equal" : "DIFFERS";
        if (keyForVerdict == "equal") ++keysBefore;
        const std::string& hash = res.value().outputSha256;
        const std::string keyDigest = KEY_DIGEST (res.value().key);
        // ADR-0045: key_digest is the recording of 2 to 15 December (renderer 0.3.0) and is not edited. What r8brain has touched has another
        // key since: with 0.3.0 in the version's place it must still be the recorded one, and without it, not.
        CHECK (res.value().key.rendererVersion == (libmDependent ? "0.3.1" : "0.3.0"));
        auto recordedAs = res.value().key;
        recordedAs.rendererVersion = "0.3.0";
        const std::string keyAsRecorded = KEY_DIGEST (recordedAs);
        CHECK ((keyAsRecorded == keyDigest) == ! libmDependent);
        sv::json::Value entry = sv::json::Value::object();
        entry.set ("sha256", hash);
        entry.set ("key_digest", keyAsRecorded);
        entry.set ("libm_dependent", libmDependent);
        recorded.set (name, entry);
        const auto& want = golden["cases"][name]["sha256"];
        std::string verdict;
        if (! want.isString()) verdict = "NO RECORDING";
        else if (want.asString() == hash) verdict = "identical";
        else verdict = libmDependent ? "DIFFERS (r8brain uses the C library: investigate)" : "DIFFERS";
        const auto& wantKey = golden["cases"][name]["key_digest"];
        const std::string keyVerdict = ! wantKey.isString() ? "NO RECORDING" : wantKey.asString() != keyAsRecorded ? "DIFFERS" : libmDependent ? "identical but for 0.3.1" : "identical";
        table << "| " << name << " | " << (libmDependent ? "r8brain (C library)" : "deterministic") << " | " << hash
              << " | " << verdict << " | " << keyDigest << " | " << keyVerdict << " | " << keyForVerdict << " |\n";
        if (verdict == "identical") ++identical;
        if (keyVerdict.rfind ("identical", 0) == 0) ++keysIdentical;
        if (! writeTo)
        {
            CHECK (want.isString());   // missing data is an error, never a pass
            if (want.isString()) CHECK (want.asString() == hash);   // every case, the repitch ones included
            // the key is text hashing only (no audio arithmetic): identical on every platform
            CHECK (wantKey.isString());
            if (wantKey.isString()) CHECK (wantKey.asString() == keyAsRecorded);
            ++compared;
        }
    };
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
        account (c.name, c.libmDependent, f.render (src, r, s, tmp.path, cancel), before);
    }

    // Conversion-only renders (convert(), §9, seventh increment), of the same integer material at each
    // export rate; the key from conversionKeyFor() before converting.
    std::vector<MemoryPcmSource> sources;
    auto sourceAt = [&] (int rate, int channels) -> const MemoryPcmSource&
    {
        SourcePcm p;
        p.sampleRate = rate;
        p.channels.assign ((std::size_t) channels, {});
        for (std::size_t i = 0; i < ints.size(); i += 2)
            for (int c = 0; c < channels; ++c) p.channels[(std::size_t) c].push_back ((float) ints[i + (std::size_t) c] / 32768.0f);
        sources.reserve (8);
        return sources.emplace_back (std::move (p));
    };
    const std::vector<Conversion> conversions = {
        { "convert 44.1 -> 48 kHz, 24-bit", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 48000; } },
        { "convert 44.1 -> 96 kHz, 16-bit TPDF", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 96000; s.bitDepth = 16; s.ditherMode = "tpdf"; } },
        { "convert 48 -> 44.1 kHz, float", true, 48000, 2, [] (RenderSettings& s) { s.sampleRate = 44100; s.floatOutput = true; s.bitDepth = 32; } },
        { "convert 96 -> 48 kHz, 24-bit", true, 96000, 2, [] (RenderSettings& s) { s.sampleRate = 48000; } },
        { "proposed: convert stereo -> mono, 44.1 -> 48 kHz, 24-bit", true, 44100, 2, [] (RenderSettings& s) { s.sampleRate = 48000; s.channels = 1; }, true },
        { "proposed: convert mono -> stereo, 24-bit", false, 44100, 1, [] (RenderSettings& s) { s.channels = 2; }, true },
    };
    for (const auto& c : conversions)
    {
        const auto& from = sourceAt (c.sourceRate, c.sourceChannels);
        RenderSettings s;
        c.setup (s);
        RenderOptions o;
        o.enableProposedMethods = c.proposed;
        FileRenderer f ({}, o);
        const auto before = f.conversionKeyFor (from.info(), s);
        CancelToken cancel;
        account (c.name, c.libmDependent, f.convert (from, s, tmp.path, cancel), before);
    }

    const std::size_t total = cases.size() + conversions.size();
    table << "platform " << platform() << ": " << identical << " of " << total << " renders and " << keysIdentical << " of "
          << total << " render keys identical to the recording; " << keysBefore << " of " << total
          << " keys given before rendering (keyFor, conversionKeyFor) equal to the render's\n";
    std::cout << table.str() << std::flush;
    if (writeTo)
    {
        record.set ("cases", recorded);
        std::ofstream (writeTo) << sv::json::write (record) << "\n";
        WARN ("wrote " << writeTo << ": review before committing");
    }
    else CHECK (compared == (int) total);
}
