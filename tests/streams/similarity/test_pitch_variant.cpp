// Pitch-variant check port (Stream E): parity with the Python reference (fixtures/pitch_variant_parity.json,
// pitch_variants.py) on analytic signals and resample_poly repitches generated identically in both
// languages, read through contract C1.
//
// Stated tolerances (RESULTS.md section 4.3, committed before the first run):
// - polyphase restorer (the Python arithmetic): per item, analysis length and fingerprint frames identical,
//   log-spectrum samples within 1e-6 dB, duration within 1e-12 s; per pair, the same candidates (count,
//   sources, order), shifts within 1e-6 semitone, gate correlations within 1e-9 with the same verdicts,
//   identical resampling fractions, each hypothesis's score within 0.005, final and unshifted scores within
//   0.005, semitones within 1e-6, the same mode and hypothesis, effective > 0 exactly when Python's is;
// - r8brain restorer: the same candidates and verdicts, final scores within 0.02, effective > 0 exactly
//   when Python's is.
#include <catch2/catch_test_macros.hpp>
#include "MemoryPcm.h"
#include "Support.h"
#include "sv/similarity/PitchVariant.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <numbers>

using namespace sv::similarity;

namespace {

std::map<std::string, svtest::Signal> pitchSignals (const sv::json::Value& fx)
{
    auto sig = svtest::paritySignals (fx);
    for (const auto& v : fx["variants"].items())
    {
        const auto& src = sig.at (v["source"].asString());
        const auto up = (std::int64_t) v["up"].asNumber(), down = (std::int64_t) v["down"].asNumber();
        svtest::Signal out;
        out.channels = src.channels;
        out.sampleRate = src.sampleRate;                      // played at the source rate: repitched
        std::vector<std::vector<double>> ch ((std::size_t) src.channels);
        for (int c = 0; c < src.channels; ++c)
        {
            std::vector<double> x (src.frames());
            for (std::size_t k = 0; k < x.size(); ++k)
                x[k] = src.interleaved[k * (std::size_t) src.channels + (std::size_t) c];
            ch[(std::size_t) c] = resamplePoly (x, up, down);
        }
        out.interleaved.resize (ch[0].size() * (std::size_t) out.channels);
        for (std::size_t k = 0; k < ch[0].size(); ++k)
            for (int c = 0; c < out.channels; ++c)
                out.interleaved[k * (std::size_t) out.channels + (std::size_t) c] = (float) ch[(std::size_t) c][k];
        sig[v["name"].asString()] = std::move (out);
    }
    return sig;
}

PitchVariantItem itemOf (const svtest::Signal& s, Restorer restorer)
{
    svtest::MemoryPcmSource src (s.interleaved, s.channels, s.sampleRate);
    auto r = preparePitchVariantItem (src, restorer);
    REQUIRE (r.ok());
    return *std::move (r);
}

} // namespace

TEST_CASE ("pitch-variant check, polyphase restorer: parity with the Python reference within the stated tolerances",
           "[similarity][pitchvar][parity]")
{
    const auto fx = svtest::loadFixture ("pitch_variant_parity.json");
    REQUIRE (fx["method"].asString() == PitchVariantParams::method);
    REQUIRE (fx["kind"].asString() == PitchVariantParams::kind);
    const auto sig = pitchSignals (fx);
    std::map<std::string, PitchVariantItem> items;
    double worstLog = 0;
    for (const auto& [name, exp] : fx["items"].members())
    {
        INFO (name);
        auto it = itemOf (sig.at (name), Restorer::polyphase);
        CHECK (std::abs (it.durationSeconds - exp["duration"].asNumber()) <= 1e-12);
        CHECK (it.analysis.size() == (std::size_t) exp["analysis_length"].asNumber());
        CHECK (it.fingerprint.frames == (int) exp["fp_frames"].asNumber());
        CHECK (it.fingerprint.rows == (int) exp["fp_rows"].asNumber());
        REQUIRE (it.logSpectrum.size() == (std::size_t) exp["log_spectrum_length"].asNumber());
        const auto& li = exp["log_spectrum_indices"].items();
        const auto& lv = exp["log_spectrum_values"].items();
        double d = 0;
        for (std::size_t k = 0; k < li.size(); ++k)
            d = std::max (d, std::abs (it.logSpectrum[(std::size_t) li[k].asNumber()] - lv[k].asNumber()));
        CHECK (d <= 1e-6);
        worstLog = std::max (worstLog, d);
        items.emplace (name, std::move (it));
    }
    double worstScore = 0, worstShift = 0, worstRho = 0;
    for (const auto& p : fx["pairs"].items())
    {
        const auto a = p["a"].asString(), b = p["b"].asString();
        INFO (a + " vs " + b);
        const auto m = verifyPitchVariant (items.at (a), items.at (b));
        const auto& cands = p["candidates"].items();
        REQUIRE (m.detail.size() == cands.size());
        CHECK (m.kept == (int) p["kept"].asNumber());
        for (std::size_t k = 0; k < cands.size(); ++k)
        {
            const auto& e = cands[k];
            const auto& c = m.detail[k];
            CHECK (c.source == e["source"].asString());
            CHECK (std::abs (c.semitones - e["semitones"].asNumber()) <= 1e-6);
            CHECK (std::abs (c.rho - e["rho"].asNumber()) <= 1e-9);
            CHECK (c.kept == e["kept"].asBool());
            worstShift = std::max (worstShift, std::abs (c.semitones - e["semitones"].asNumber()));
            worstRho = std::max (worstRho, std::abs (c.rho - e["rho"].asNumber()));
            if (c.kept && e["kept"].asBool())
            {
                CHECK (c.up == (std::int64_t) e["up"].asNumber());
                CHECK (c.down == (std::int64_t) e["down"].asNumber());
                CHECK (c.restoredFrames == (int) e["restored_frames"].asNumber());
                CHECK (std::abs (c.varispeedScore - e["varispeed_score"].asNumber()) <= 0.005);
                CHECK (std::abs (c.keepDurationScore - e["keep_duration_score"].asNumber()) <= 0.005);
                worstScore = std::max ({ worstScore, std::abs (c.varispeedScore - e["varispeed_score"].asNumber()),
                                         std::abs (c.keepDurationScore - e["keep_duration_score"].asNumber()) });
            }
        }
        CHECK (std::abs (m.score - p["score"].asNumber()) <= 0.005);
        CHECK (std::abs (m.unshifted - p["unshifted"].asNumber()) <= 0.005);
        CHECK (std::abs (m.semitones - p["semitones"].asNumber()) <= 1e-6);
        CHECK (m.mode == p["mode"].asString());
        CHECK (m.matchedAs == p["matched_as"].asString());
        CHECK ((m.effective() > 0) == (p["effective"].asNumber() > 0));
        worstScore = std::max ({ worstScore, std::abs (m.score - p["score"].asNumber()), std::abs (m.unshifted - p["unshifted"].asNumber()) });
        std::printf ("similarity parity: pitch-variant polyphase %-6s vs %-12s candidates %zu kept %d: score C++ %.4f Python %.4f, "
                     "shift %+.3f, %s, unshifted %.4f / %.4f\n", a.c_str(), b.c_str(), m.detail.size(), m.kept, m.score,
                     p["score"].asNumber(), m.semitones, m.mode.c_str(), m.unshifted, p["unshifted"].asNumber());
    }
    std::printf ("similarity parity: pitch-variant polyphase worst: log spectrum %.2e dB, shift %.2e st, gate correlation %.2e, score %.2e\n",
                 worstLog, worstShift, worstRho, worstScore);
}

TEST_CASE ("pitch-variant check, r8brain restorer: the same candidates and verdicts, scores within 0.02",
           "[similarity][pitchvar][parity]")
{
    const auto fx = svtest::loadFixture ("pitch_variant_parity.json");
    const auto sig = pitchSignals (fx);
    std::map<std::string, PitchVariantItem> items;
    for (const auto& [name, exp] : fx["items"].members())
        items.emplace (name, itemOf (sig.at (name), Restorer::r8brain));
    double worst = 0;
    for (const auto& p : fx["pairs"].items())
    {
        const auto a = p["a"].asString(), b = p["b"].asString();
        INFO (a + " vs " + b);
        const auto m = verifyPitchVariant (items.at (a), items.at (b));
        const auto& cands = p["candidates"].items();
        REQUIRE (m.detail.size() == cands.size());
        for (std::size_t k = 0; k < cands.size(); ++k)
        {
            CHECK (m.detail[k].source == cands[k]["source"].asString());
            CHECK (m.detail[k].kept == cands[k]["kept"].asBool());
        }
        CHECK (std::abs (m.score - p["score"].asNumber()) <= 0.02);
        CHECK ((m.effective() > 0) == (p["effective"].asNumber() > 0));
        worst = std::max (worst, std::abs (m.score - p["score"].asNumber()));
        std::printf ("similarity parity: pitch-variant r8brain %-6s vs %-12s score C++ %.4f Python %.4f (difference %+.4f), unshifted %.4f / %.4f\n",
                     a.c_str(), b.c_str(), m.score, p["score"].asNumber(), m.score - p["score"].asNumber(), m.unshifted, p["unshifted"].asNumber());
    }
    std::printf ("similarity parity: pitch-variant r8brain worst score difference %.4f\n", worst);
}

TEST_CASE ("pitch-variant check: a suggestion is a pair of kind pitch_variant with no automatic action", "[similarity][pitchvar]")
{
    const auto fx = svtest::loadFixture ("pitch_variant_parity.json");
    const auto sig = pitchSignals (fx);
    const auto a = itemOf (sig.at ("kick"), Restorer::r8brain), b = itemOf (sig.at ("kick_up2"), Restorer::r8brain);
    const auto m = verifyPitchVariant (a, b);
    const auto s = pitchVariantSuggestion (m, 0.9043062200956938);
    REQUIRE (s.has_value());
    CHECK (std::string (PitchVariantSuggestion::kind) == "pitch_variant");
    CHECK (std::string (PitchVariantSuggestion::method) == "pitch-variant/0.1-proto");
    CHECK_FALSE (PitchVariantSuggestion::automaticAction);
    CHECK (std::abs (s->semitones - 2.0) < 0.05);
    CHECK (s->mode == "varispeed");
    CHECK_FALSE (pitchVariantSuggestion (m, 1.01).has_value());
    // An unshifted copy is never a pitch variant.
    const auto g = itemOf (sig.at ("kick_gain"), Restorer::r8brain);
    CHECK (verifyPitchVariant (a, g).effective() == 0.0);
    // Items prepared with different restorers are never compared.
    const auto p = itemOf (sig.at ("kick_up2"), Restorer::polyphase);
    CHECK_THROWS_AS (verifyPitchVariant (a, p), std::invalid_argument);
}

TEST_CASE ("pitch-variant check: the two relationships, Repitched copy and Same sound, other note, kept apart", "[similarity][pitchvar]")
{
    const auto fx = svtest::loadFixture ("pitch_variant_parity.json");
    const auto sig = pitchSignals (fx);
    const double T = 0.9043062200956938;
    // A sampler-style repitch (the durations scale with the shift): "Repitched copy".
    const auto kick = itemOf (sig.at ("kick"), Restorer::r8brain), up2 = itemOf (sig.at ("kick_up2"), Restorer::r8brain);
    const auto m = verifyPitchVariant (kick, up2);
    CHECK (pitchRelation (m, T) == PitchRelation::repitchedCopy);
    CHECK (std::string (pitchRelationLabel (PitchRelation::repitchedCopy)) == "Repitched copy");
    CHECK (std::string (pitchRelationId (PitchRelation::repitchedCopy)) == "repitched_copy");
    REQUIRE (pitchVariantSuggestion (m, T).has_value());
    CHECK (pitchVariantSuggestion (m, T)->relation == PitchRelation::repitchedCopy);
    // The same note two semitones higher with the same duration (another note, or a duration-kept shift):
    // "Same sound, other note", never a repitched copy.
    svtest::Signal a, b;
    for (std::size_t k = 0; k < 30870; ++k)
    {
        const double t = (double) k / 44100.0, e = std::exp (-t / 0.5);
        a.interleaved.push_back ((float) (std::sin (2 * std::numbers::pi * 440.0 * t) * e));
        b.interleaved.push_back ((float) (std::sin (2 * std::numbers::pi * 440.0 * std::pow (2.0, 2.0 / 12.0) * t) * e));
    }
    const auto ia = itemOf (a, Restorer::r8brain), ib = itemOf (b, Restorer::r8brain);
    const auto n = verifyPitchVariant (ia, ib);
    INFO ("score " << n.score << " unshifted " << n.unshifted << " shift " << n.semitones << " mode " << n.mode);
    CHECK (n.mode == "keep_duration");
    CHECK (pitchRelation (n, T) == PitchRelation::sameSoundOtherNote);
    CHECK (std::string (pitchRelationLabel (PitchRelation::sameSoundOtherNote)) == "Same sound, other note");
    CHECK (std::string (pitchRelationId (PitchRelation::sameSoundOtherNote)) == "same_sound_other_note");
    // Below the threshold or not a pitch variant at all: no relationship, no suggestion.
    CHECK (pitchRelation (n, 1.01) == PitchRelation::none);
    const auto gain = itemOf (sig.at ("kick_gain"), Restorer::r8brain);
    CHECK (pitchRelation (verifyPitchVariant (kick, gain), T) == PitchRelation::none);
    CHECK (std::string (pitchRelationLabel (PitchRelation::none)).empty());
}

TEST_CASE ("pitch-variant check: limitDenominatorReal equals Python's Fraction(x).limit_denominator", "[similarity][pitchvar]")
{
    // Expected values from CPython 3.13: Fraction(11025 * 2 ** (st / 12) / 22050).limit_denominator(1000).
    const double cases[][3] = { { -12, 1, 4 }, { -2, 445, 999 }, { -1, 412, 873 }, { 1, 98, 185 }, { 2, 527, 939 }, { 12, 1, 1 },
                                { 0.37, 402, 787 }, { 7.9, 363, 460 }, { -11.93, 62, 247 }, { 12.5, 281, 273 } };
    for (const auto& c : cases)
    {
        INFO (c[0]);
        const auto [num, den] = limitDenominatorReal (11025.0 * std::pow (2.0, c[0] / 12.0) / 22050.0, 1000);
        CHECK (num == (std::int64_t) c[1]);
        CHECK (den == (std::int64_t) c[2]);
    }
    CHECK (limitDenominatorReal (0.459375, 4000) == std::pair<std::int64_t, std::int64_t> { 147, 320 });
    CHECK (limitDenominatorReal (1.0 / 3.0, 1000) == std::pair<std::int64_t, std::int64_t> { 1, 3 });
    CHECK (limitDenominatorReal (std::sqrt (2.0), 1000) == std::pair<std::int64_t, std::int64_t> { 1393, 985 });
    CHECK (limitDenominatorReal (255.9, 7) == std::pair<std::int64_t, std::int64_t> { 1791, 7 });
    CHECK_THROWS_AS (limitDenominatorReal (0.0, 10), std::invalid_argument);
    CHECK_THROWS_AS (limitDenominatorReal (1000.0, 10), std::invalid_argument);
}

TEST_CASE ("pitch-variant check: frame warping and C1 errors", "[similarity][pitchvar]")
{
    Fingerprint fp;
    fp.rows = 3;
    fp.frames = 5;
    fp.wordsPerFrame = 1;
    fp.durationSeconds = 1.0;
    for (int f = 0; f < 5; ++f)
    {
        fp.sign.push_back ((std::uint64_t) f);
        fp.mask.push_back (7);
    }
    const auto w = pitchvar::warpFrames (fp, 2.5);          // frames 0, 2.5 -> 2 (ties to even)
    REQUIRE (w.frames == 2);
    CHECK (w.sign[0] == 0);
    CHECK (w.sign[1] == 2);
    CHECK (std::abs (w.durationSeconds - 0.4) < 1e-12);
    const auto w2 = pitchvar::warpFrames (fp, 0.5);         // 9 frames: 0,0(0.5 -> 0),1,2(1.5 -> 2),2,2(2.5 -> 2),3,4(3.5 -> 4),4
    REQUIRE (w2.frames == 9);
    const std::uint64_t expected[] = { 0, 0, 1, 2, 2, 2, 3, 4, 4 };
    for (int i = 0; i < 9; ++i)
        CHECK (w2.sign[(std::size_t) i] == expected[i]);

    svtest::MemoryPcmSource src (std::vector<float> (4410, 0.1f), 1, 44100);
    src.failWith = sv::contracts::pcmErrorRead;
    const auto r = preparePitchVariantItem (src);
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == "read_error");
    svtest::MemoryPcmSource bad (std::vector<float> (10, 0.1f), 1, 0.0);
    CHECK (preparePitchVariantItem (bad).error().code == "invalid_pcm");
}
