// SV-ENG-018 (D3, ADR-0042) with the editor's own renders: what a clip says about its place in the source is true, for pitch, crop, reverse, A and B, at
// the source's rate and at others. The source is a sum of slow sines, so its value at any place, also between frames, has a formula that no product code shares.
#include "EditorTestSupport.h"
#include "sv/editor/EditorDocument.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace sv::editor;
namespace rd = sv::render;
namespace rc = sv::recipe;
using sv::engine::AuditionEngine;

namespace {
constexpr double pi = 3.14159265358979323846;
constexpr std::int64_t frames = 60000;
double wave (double frame) { return 0.2 * std::sin (2 * pi * 311 * frame / 44100) + 0.2 * std::sin (2 * pi * 97.3 * frame / 44100 + 1) + 0.1 * std::sin (2 * pi * 1203.7 * frame / 44100 + 2); }
std::shared_ptr<rd::SourcePcm> source()
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = 44100;
    p->channels.assign (1, std::vector<float> ((std::size_t) frames));
    for (std::int64_t i = 0; i < frames; ++i) p->channels[0][(std::size_t) i] = (float) wave ((double) i);
    return p;
}
rc::Recipe neutral (const rd::SourcePcm& p) { return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, 1, p.frames() }); }
double render_step (double source, double out) { return source / out; }
struct Change { const char* name; std::int64_t start, end, semitones; double cents; bool reverse; };
const Change changes[] = { { "neutral", 0, frames, 0, 0, false }, { "crop", 1234, 50001, 0, 0, false }, { "+7", 0, frames, 7, 0, false }, { "-12, 5 cents", 0, frames, -12, 5, false },
                           { "crop, +3", 5000, 47111, 3, 0, false }, { "reversed", 0, frames, 0, 0, true }, { "reversed, crop, -5", 2000, 55555, -5, 0, true } };
rc::Recipe with (const rd::SourcePcm& p, const Change& c)
{
    auto r = neutral (p);
    r.region.startFrame = c.start; r.region.endFrame = c.end; r.region.reverse = c.reverse;
    r.pitch.transposeSemitones = c.semitones; r.pitch.fineCents = c.cents;
    return r;
}
}

TEST_CASE ("ADR-0042: every clip of the editor says truly which place of the source its frames are", "[editor][d3]")
{
    const auto pcm = source();
    for (const double device : { 44100.0, 48000.0, 96000.0 })
    {
        const auto check = [&] (const std::string& name, const sv::engine::ClipPtr& clip)
        {
            double worst = 0;
            for (std::int64_t i = 2000; i < clip->frames() - 2000; ++i) worst = std::max (worst, std::abs (clip->samples[(std::size_t) i] - wave (clip->timeline.at ((double) i))));
            std::printf ("place in the source, %-20s at %5.0f Hz: the sound is the source's at that place within %.1e\n", name.c_str(), device, worst);
            CHECK (clip->timeline.source == pcm.get());
            CHECK (worst < 1e-4);         // one frame beside it would be 0.03
        };
        for (const auto& c : changes)
        {
            const auto made = EditorDocument::processedClip (pcm, with (*pcm, c), device, 1);
            REQUIRE (made.ok());
            check (c.name, *made);
        }
        check ("B, the original", EditorDocument::originalClip (*pcm, device, 2));
    }
}

TEST_CASE ("ADR-0042: from each of the editor's renders to each other, played by the engine: the place of the source is kept", "[editor][d3]")
{
    const auto pcm = source();
    std::vector<sv::engine::ClipPtr> clips { EditorDocument::originalClip (*pcm, 48000, 2) };
    for (const auto& c : changes) { auto made = EditorDocument::processedClip (pcm, with (*pcm, c), 48000, 1); REQUIRE (made.ok()); clips.push_back (*made); }
    for (std::size_t a = 0; a < clips.size(); ++a)
        for (std::size_t b = 0; b < clips.size(); ++b)
        {
            INFO (a << " to " << b);
            AuditionEngine e;
            e.prepare (48000, 256);
            std::vector<float> l (256), r (256);
            float* out[2] { l.data(), r.data() };
            const std::int64_t start = clips[a]->frames() / 2;           // inside every crop here
            e.play (clips[a], true, start);
            for (int i = 0; i < 6; ++i) e.process (out, 2, 256);
            e.exchangeAtPlace (clips[b], true, AuditionEngine::Place::source, AuditionEngine::Curve::equalPower);
            for (int i = 0; i < 2; ++i) e.process (out, 2, 256);
            e.process (out, 2, 256);
            const double place = clips[a]->timeline.at ((double) (start + 6 * 256));       // the source's frame at the exchange
            double worst = 0;
            for (int i = 0; i < 256; ++i) worst = std::max (worst, std::abs (l[(std::size_t) i] - wave (place + (512 + i) * clips[b]->timeline.step)));
            CHECK (worst < 0.5 * std::abs (clips[b]->timeline.step) * 0.045 + 1e-4);       // half a frame of the clip, times the source's steepest slope
        }
}

TEST_CASE ("ADR-0042: only a crop, beside what ADR-0038 allows, is the same signal at another frame", "[editor][d3]")
{
    const auto pcm = source();
    const auto plain = neutral (*pcm);
    auto x = plain;
    x.region.startFrame = 100; x.region.endFrame -= 7; x.level.gainDb = -3;
    CHECK (sameSoundOtherCrop (plain, x)); CHECK (sameSoundOtherCrop (x, plain)); CHECK (sameSoundOtherCrop (plain, plain)); CHECK_FALSE (sameSoundSamePlace (plain, x));
    auto y = x; y.pitch.fineCents = 5; CHECK_FALSE (sameSoundOtherCrop (plain, y));
    y = x; y.region.reverse = true; CHECK_FALSE (sameSoundOtherCrop (plain, y));
    y = x; y.source.audioHash = "xxh3-128:00000000000000000000000000000000"; CHECK_FALSE (sameSoundOtherCrop (plain, y));
}

TEST_CASE ("ADR-0042 with ADR-0040: a clip of the Classic Akai style says which place of the source it is at, by the rule of the stretch", "[editor][d3][akai]")
{
    const auto pcm = source();
    for (const auto algorithm : { rc::TimeAlgorithm::akaiClassic, rc::TimeAlgorithm::akaiRevised, rc::TimeAlgorithm::akaiHard })
        for (const double ratio : { 0.25, 0.8, 1.6, 4.0 })
            for (const auto& c : { Change { "whole", 0, frames, 0, 0, false }, Change { "crop, +3", 5000, 47111, 3, 0, false } })
                for (const double device : { 44100.0, 48000.0 })
                {
                    auto r = with (*pcm, c);
                    r.time.mode = rc::TimeMode::ratio; r.time.ratio = ratio; r.time.algorithm = algorithm; r.time.akai = rc::AkaiParams {}; r.time.akai->cycleLength = 400;
                    const auto made = EditorDocument::processedClip (pcm, r, device, 1);
                    REQUIRE (made.ok());
                    const auto& clip = **made;
                    // stage 5b reads at output place / ratio, before it the pitch at its own speed: together straight from the first to the last source frame
                    const double n = (double) (c.end - c.start), step = render_step (n, (double) clip.frames());
                    double worst = 0;
                    for (std::int64_t i = 0; i < clip.frames(); i += 997) worst = std::max (worst, std::abs (clip.timeline.at ((double) i) - ((double) c.start + (double) i * step)));
                    INFO (ratio << " " << c.name << " " << device);
                    CHECK (clip.timeline.source == pcm.get());
                    CHECK (worst < 4.0);          // rounded lengths at both rates: under one output frame of 4 source frames
                }
}
