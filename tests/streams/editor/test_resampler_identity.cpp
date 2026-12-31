// D-73 (SV-ENG-053, ADR-0045, Review 12 ruling 1): Repitch alone, with the Classic Akai stretch and with effects, from every kind of file the
// app decodes itself, and that the preview plays what the file holds. Generated tones only (tests/fixtures/encoded).
#include "EditorTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/editor/EditorDocument.h"
#include "sv/engine/Audition.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <map>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

rc::Recipe neutral (const sv::contracts::PcmInfo& i)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", i.pcmHash, (std::int64_t) i.sampleRate, i.channels, i.frames });
}
void repitch (rc::Recipe& r) { r.pitch.transposeSemitones = 3; r.pitch.fineCents = 17; }
void akai (rc::Recipe& r)
{
    r.time.mode = rc::TimeMode::ratio; r.time.ratio = 1.3; r.time.algorithm = rc::TimeAlgorithm::akaiRevised; r.time.akai = rc::AkaiParams { 1000, std::nullopt };
}
void effects (rc::Recipe& r)
{
    r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.eq.biquad/1", std::nullopt, rc::EqParams { std::nullopt, { { rc::EqBandKind::peak, 1000.0, -6.0, 2.0 } } } });
    r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.width/1", std::nullopt, rc::StereoWidthParams { 1.4, std::nullopt } });
    r.effects.push_back ({ "0c6270f9-3f9b-5ced-8d6d-18f970136a4c", false, "tg.vintage/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::mpc60, 0.3, 0.7 } });
}

} // namespace

TEST_CASE ("resampler identity: Repitch alone, with Akai and with effects, from WAV, FLAC, AIFF, MP3 and Ogg: file, preview and key agree", "[editor][render][akai][renderer-identity]")
{
    svtest::TempDir tmp;
    const auto encoded = svtest::sourceDir() / "tests" / "fixtures" / "encoded";
    std::map<std::string, std::map<std::string, std::string>> audio;       // edit -> file -> SHA-256 of the rendered WAV
    std::map<std::string, std::string> pcm;
    for (const std::string name : { "tone440.flac", "tone440.aiff", "tone440.mp3", "tone440.ogg" })
    {
        INFO (name);
        const auto before = svtest::editor::fileSha256 (encoded / name);
        auto reader = sv::audio::PcmReader::open (encoded / name);
        REQUIRE (reader.ok());
        const auto& info = (*reader)->info();
        REQUIRE (info.channels == 2);
        pcm[name] = info.pcmHash;
        auto whole = readAll (**reader);
        REQUIRE (whole.ok());
        const auto held = std::make_shared<const SourcePcm> (*std::move (whole));
        const std::vector<std::pair<std::string, std::vector<void (*) (rc::Recipe&)>>> edits = {
            { "repitch", { repitch } }, { "repitch, akai", { repitch, akai } }, { "repitch, akai, effects", { repitch, akai, effects } }, { "akai, effects", { akai, effects } } };
        for (const auto& [what, steps] : edits)
        {
            INFO (what);
            auto r = neutral (info);
            for (auto* step : steps) step (r);
            // a saved recipe is read back as the same text, for the same renderer definition
            const auto text = rc::canonicalJson (r);
            const auto back = rc::parse (text).recipe;
            REQUIRE (back.has_value());
            CHECK (rc::canonicalJson (*back) == text);
            CHECK (back->engine.renderVersion == "0.3.0");

            RenderSettings s;
            s.bitDepth = 32; s.floatOutput = true;
            FileRenderer f;
            const auto key = f.keyFor (info, *back, s);
            REQUIRE (key.ok());
            CHECK (key->rendererVersion == (what == "akai, effects" ? "0.3.0" : "0.3.1"));
            CancelToken go;
            const auto made = f.render (**reader, *back, s, tmp.path, go);
            REQUIRE (made.ok());
            CHECK (made->key == *key);
            CHECK (made->frames == outputFrames (r));
            audio[what][name] = made->outputSha256;

            // the preview at the source's rate is the file, sample for sample; at another rate it is the file resampled by the engine
            auto file = sv::audio::PcmReader::open (made->file);
            REQUIRE (file.ok());
            const auto written = readAll (**file);
            REQUIRE (written.ok());
            std::vector<float> interleaved;
            for (std::int64_t i = 0; i < written->frames(); ++i) for (const auto& c : written->channels) interleaved.push_back (c[(std::size_t) i]);
            for (const double rate : { 44100.0, 48000.0 })
            {
                const auto clip = sv::editor::EditorDocument::processedClip (held, *back, rate, 1, {});
                REQUIRE (clip.ok());
                const auto want = rate == 44100.0 ? interleaved : sv::engine::resampleInterleaved (interleaved, 2, 44100, rate);
                CHECK (std::equal (want.begin(), want.end(), (*clip)->samples.begin(), (*clip)->samples.end()));
            }
            bool finite = true;
            float most = 0;
            for (const float x : interleaved) { finite = finite && std::isfinite (x); most = std::max (most, std::abs (x)); }
            CHECK (finite);
            CHECK (most > 0.1f);
        }
        CHECK (svtest::editor::fileSha256 (encoded / name) == before);
    }
    // FLAC and AIFF hold the same 16-bit tone: one source, so one sound after every edit
    REQUIRE (pcm["tone440.flac"] == pcm["tone440.aiff"]);
    for (const auto& [what, files] : audio) { INFO (what); CHECK (files.at ("tone440.flac") == files.at ("tone440.aiff")); }
}
