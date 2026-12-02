// Fingerprint port (Stream E): parity with the Python reference (fixtures/fingerprint_parity.json) on
// analytic test signals generated identically in both languages (Support.h synth()).
//
// Stated tolerances (the FFT, log10 and summation order differ from NumPy/SciPy in the last bits):
// - frame and row counts: identical;
// - mask bits: at most 0.1 % of cells differ; sign bits: at most 0.1 % of the cells unmasked in both;
// - pair scores: within 0.005, the same "comparable" verdict, and the same offset where it is unique;
// - resampler: every checked sample within 1e-9 (absolute) of scipy.signal.resample_poly.
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/core/Hash.h"
#include "sv/similarity/Fingerprint.h"

#include <cmath>
#include <cstdio>
#include <map>

using namespace sv::similarity;

namespace {

std::map<std::string, svtest::Signal> paritySignals (const sv::json::Value& fx)
{
    std::map<std::string, svtest::Signal> out;
    for (const auto& s : fx["signals"].items())
        out[s["name"].asString()] = svtest::synth (s);
    for (const auto& d : fx["derived"].items())
    {
        const auto& src = out.at (d["source"].asString());
        svtest::Signal v;
        if (d["trim"].isNumber())
        {
            const auto cut = (std::size_t) d["trim"].asNumber() * (std::size_t) src.channels;
            v = src;
            v.interleaved.erase (v.interleaved.begin(), v.interleaved.begin() + (std::ptrdiff_t) cut);
        }
        else
        {
            const auto up = (std::int64_t) d["resample"].items()[0].asNumber(), down = (std::int64_t) d["resample"].items()[1].asNumber();
            v.channels = src.channels;
            v.sampleRate = (int) (src.sampleRate * up / down);
            std::vector<std::vector<double>> ch ((std::size_t) src.channels);
            for (int c = 0; c < src.channels; ++c)
            {
                std::vector<double> x (src.frames());
                for (std::size_t k = 0; k < x.size(); ++k)
                    x[k] = src.interleaved[k * (std::size_t) src.channels + (std::size_t) c];
                ch[(std::size_t) c] = resamplePoly (x, up, down);
            }
            v.interleaved.resize (ch[0].size() * (std::size_t) v.channels);
            for (std::size_t k = 0; k < ch[0].size(); ++k)
                for (int c = 0; c < v.channels; ++c)
                    v.interleaved[k * (std::size_t) v.channels + (std::size_t) c] = (float) ch[(std::size_t) c][k];
        }
        out[d["name"].asString()] = std::move (v);
    }
    return out;
}

Fingerprint fpOf (const svtest::Signal& s)
{
    return fingerprint (s.interleaved.data(), (std::int64_t) s.frames(), s.channels, s.sampleRate);
}

} // namespace

TEST_CASE ("fingerprint: limitDenominator equals Python's Fraction.limit_denominator(4000)", "[similarity][fingerprint]")
{
    const std::int64_t cases[][3] = { { 44100, 1, 4 }, { 48000, 147, 640 }, { 44101, 1, 4 }, { 96000, 147, 1280 }, { 7, 1575, 1 },
                                      { 192000, 147, 2560 }, { 32000, 441, 1280 }, { 12345, 735, 823 }, { 88200, 1, 8 },
                                      { 11025, 1, 1 }, { 8000, 441, 320 }, { 50001, 525, 2381 } };
    for (const auto& c : cases)
    {
        const auto [num, den] = limitDenominator (11025, c[0], 4000);
        INFO (c[0]);
        CHECK (num == c[1]);
        CHECK (den == c[2]);
    }
}

TEST_CASE ("fingerprint: the resampler matches scipy.signal.resample_poly", "[similarity][fingerprint][parity]")
{
    const auto fx = svtest::loadFixture ("fingerprint_parity.json");
    const auto sig = paritySignals (fx);
    const auto& tone = sig.at ("tone");
    std::vector<double> x (tone.frames());
    for (std::size_t k = 0; k < x.size(); ++k)
        x[k] = tone.interleaved[k];
    for (const auto& r : fx["resample"].items())
    {
        const auto y = resamplePoly (x, (std::int64_t) r["up"].asNumber(), (std::int64_t) r["down"].asNumber());
        REQUIRE (y.size() == (std::size_t) r["length"].asNumber());
        double maxErr = 0;
        const auto& idx = r["indices"].items();
        const auto& val = r["values"].items();
        for (std::size_t i = 0; i < idx.size(); ++i)
            maxErr = std::max (maxErr, std::fabs (y[(std::size_t) idx[i].asNumber()] - val[i].asNumber()));
        double sum = 0;
        for (double v : y)
            sum += v;
        std::printf ("similarity parity: resample %d/%d max |error| over 33 samples %.3g, sum error %.3g\n",
                     (int) r["up"].asNumber(), (int) r["down"].asNumber(), maxErr, std::fabs (sum - r["sum"].asNumber()));
        CHECK (maxErr <= 1e-9);
        CHECK (std::fabs (sum - r["sum"].asNumber()) <= 1e-7);
    }
}

TEST_CASE ("fingerprint: bits and pair scores match the Python reference within the stated tolerances", "[similarity][fingerprint][parity]")
{
    const auto fx = svtest::loadFixture ("fingerprint_parity.json");
    const auto sig = paritySignals (fx);
    std::map<std::string, Fingerprint> fps;
    for (const auto& [name, s] : sig)
        fps[name] = fpOf (s);
    for (const auto& [name, ref] : fx["fingerprints"].members())
    {
        const auto& f = fps.at (name);
        const int rows = (int) ref["rows"].asNumber(), frames = (int) ref["frames"].asNumber();
        INFO (name);
        REQUIRE (f.rows == rows);
        REQUIRE (f.frames == frames);
        const auto sign = svtest::unpackHexBits (ref["sign"].asString(), (std::size_t) rows * (std::size_t) frames);
        const auto mask = svtest::unpackHexBits (ref["mask"].asString(), (std::size_t) rows * (std::size_t) frames);
        std::size_t maskDiff = 0, both = 0, signDiff = 0;
        for (int fr = 0; fr < frames; ++fr)
            for (int r = 0; r < rows; ++r)
            {
                const std::size_t i = (std::size_t) fr * (std::size_t) rows + (std::size_t) r;
                const bool m = f.maskAt (r, fr);
                maskDiff += (m != (bool) mask[i]) ? 1 : 0;
                if (m && mask[i])
                {
                    ++both;
                    signDiff += (f.signAt (r, fr) != (bool) sign[i]) ? 1 : 0;
                }
            }
        const double cells = (double) rows * frames;
        std::printf ("similarity parity: %-12s %d x %d cells, mask differs in %zu, sign differs in %zu of %zu jointly unmasked\n",
                     name.c_str(), rows, frames, maskDiff, signDiff, both);
        CHECK ((double) maskDiff <= 0.001 * cells);
        CHECK ((double) signDiff <= 0.001 * (double) both);
        CHECK (std::fabs (f.durationSeconds - ref["duration"].asNumber()) < 1e-12);
    }
    for (const auto& p : fx["pairs"].items())
    {
        const auto m = compare (fps.at (p["a"].asString()), fps.at (p["b"].asString()));
        INFO (p["a"].asString() << " vs " << p["b"].asString() << ": C++ " << m.score << " at " << m.offsetFrames << ", Python "
              << p["score"].asNumber() << " at " << p["offset"].asNumber());
        std::printf ("similarity parity: %s vs %s: C++ %.6f, Python %.6f\n", p["a"].asString().c_str(), p["b"].asString().c_str(),
                     m.score, p["score"].asNumber());
        CHECK (m.comparable == p["comparable"].asBool());
        CHECK (std::fabs (m.score - p["score"].asNumber()) <= 0.005);
    }
    // The trim's offset is unique: exactly 10 frames, as constructed (2560 samples at 44.1 kHz).
    const auto t = compare (fps.at ("kick"), fps.at ("kick_trim10"));
    CHECK (t.offsetFrames == 10);
}

TEST_CASE ("fingerprint: streaming in blocks equals one call; the source is not modified", "[similarity][fingerprint]")
{
    const auto fx = svtest::loadFixture ("fingerprint_parity.json");
    const auto sig = paritySignals (fx);
    const auto& chord = sig.at ("chord");
    const auto before = sv::xxh3_128 (chord.interleaved.data(), chord.interleaved.size() * sizeof (float));
    const auto whole = fpOf (chord);
    FingerprintBuilder b (chord.sampleRate, chord.channels);
    std::size_t done = 0;
    for (std::size_t block : { 1u, 7u, 4096u, 333u })
        for (int rep = 0; rep < 3 && done < chord.frames(); ++rep)
        {
            const std::size_t n = std::min (block, chord.frames() - done);
            b.add (chord.interleaved.data() + done * (std::size_t) chord.channels, (std::int64_t) n);
            done += n;
        }
    b.add (chord.interleaved.data() + done * (std::size_t) chord.channels, (std::int64_t) (chord.frames() - done));
    const auto streamed = b.finish();
    CHECK (streamed.sign == whole.sign);
    CHECK (streamed.mask == whole.mask);
    CHECK (sv::xxh3_128 (chord.interleaved.data(), chord.interleaved.size() * sizeof (float)) == before);
    CHECK (compare (whole, whole).score == 1.0);
}

TEST_CASE ("fingerprint: only the first maxSeconds count; silence and other parameters", "[similarity][fingerprint]")
{
    const auto fx = svtest::loadFixture ("fingerprint_parity.json");
    const auto sig = paritySignals (fx);
    const auto& kick = sig.at ("kick");
    FpParams shortP;
    shortP.maxSeconds = 0.25;
    const auto a = fingerprint (kick.interleaved.data(), (std::int64_t) kick.frames(), 1, kick.sampleRate, shortP);
    CHECK (a.durationSeconds == 0.25);
    CHECK (a.frames == (int) ((0.25 * 11025 + 512 - 512) / 64) + 1);
    CHECK_THROWS_AS (compare (a, fpOf (kick)), std::invalid_argument);     // different parameters: never compared
    const std::vector<float> silence (4410, 0.0f);
    const auto z = fingerprint (silence.data(), 4410, 1, 44100);
    CHECK (z.maskedCells() == 0);
    const auto m = compare (z, fpOf (kick));
    CHECK_FALSE (m.comparable);
    CHECK (m.score == 0.0);
    CHECK (z.packedBytes() == 2 * (((std::size_t) z.rows * (std::size_t) z.frames + 7) / 8));
}
