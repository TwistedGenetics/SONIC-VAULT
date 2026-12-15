// Spectral summary port `fp-summary/0.1-proto` (Stream E, session of 15 December 2026): parity with the Python
// reference (fixtures/spectral_summary_parity.json, fingerprint.summary_vector with PHILIPS parameters) on the
// analytic signals generated identically in both languages (Support.h synth()). Also the combined feature
// extraction the integrated app uses (one read of a C1 source gives exactly what each method's own function
// gives) and the fingerprint cache format SVFP 1 (a decoded fingerprint compares exactly like the original).
//
// Stated tolerances, written before the first run (the signals are regenerated here, so a float32 input
// sample may differ from Python's in its last bit; NumPy's matrix product and pairwise sums add in another
// order than these loops):
// - analysis-signal length and frame count: identical;
// - the mel bank's row sums: within 1e-12 (relative);
// - the total band power: within 1e-9 (relative);
// - each of the 66 vector components: within 1e-6 (absolute); cosine with Python's vector at least 1 - 1e-9;
// - silence: no vector in C++ (Python returns the zero vector, which has no direction).
#include <catch2/catch_test_macros.hpp>
#include "MemoryPcm.h"
#include "Support.h"
#include "sv/similarity/PitchInvariant.h"
#include "sv/similarity/SimilarityFeatures.h"
#include "sv/similarity/SpectralSummary.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

using namespace sv::similarity;
using S = SpectralSummary;

namespace {

std::vector<double> monoOf (const svtest::Signal& s)
{
    std::vector<double> m (s.frames());
    for (std::size_t k = 0; k < m.size(); ++k)
    {
        double v = s.interleaved[k * (std::size_t) s.channels];
        for (int c = 1; c < s.channels; ++c)
            v += s.interleaved[k * (std::size_t) s.channels + (std::size_t) c];
        m[k] = s.channels == 1 ? v : v / s.channels;
    }
    return m;
}

bool sameMatches (const Fingerprint& a, const Fingerprint& b, const Fingerprint& other)
{
    const auto x = compare (a, other), y = compare (b, other);
    return x.comparable == y.comparable && x.score == y.score && x.offsetFrames == y.offsetFrames && x.overlapCells == y.overlapCells;
}

} // namespace

TEST_CASE ("spectral summary: parity with the Python reference on the analytic signals", "[similarity][spectral][parity]")
{
    const auto fx = svtest::loadFixture ("spectral_summary_parity.json");
    REQUIRE (fx["method"].asString() == S::method);
    {
        const auto bank = spectral::melBank();
        const auto& sums = fx["mel_bank_row_sums"].items();
        REQUIRE ((int) sums.size() == S::bands);
        for (int b = 0; b < S::bands; ++b)
        {
            double s = 0.0;
            for (int k = 0; k <= S::nFft / 2; ++k)
                s += bank[(std::size_t) b * (S::nFft / 2 + 1) + (std::size_t) k];
            const double want = sums[(std::size_t) b].asNumber();
            CHECK (std::abs (s - want) <= 1e-12 * std::max (1.0, std::abs (want)));
        }
    }
    const auto signals = svtest::paritySignals (fx);
    int compared = 0;
    double worst = 0.0, worstCos = 1.0;
    for (const auto& [name, sig] : signals)
    {
        INFO (name);
        const auto& want = fx["items"][name];
        REQUIRE (want.isObject());
        const auto mono = monoOf (sig);
        const auto v = spectralSummaryMono (mono.data(), (std::int64_t) mono.size(), sig.sampleRate);
        double norm = 0.0;
        std::vector<double> ref;
        for (const auto& x : want["vector"].items())
        {
            ref.push_back (x.asNumber());
            norm += x.asNumber() * x.asNumber();
        }
        if (norm == 0.0)
        {
            CHECK (v.empty());   // silence: no direction, no vector
            ++compared;
            continue;
        }
        REQUIRE ((int) v.size() == S::dimension);
        REQUIRE (ref.size() == v.size());
        double ab = 0.0, aa = 0.0;
        for (std::size_t k = 0; k < v.size(); ++k)
        {
            worst = std::max (worst, std::abs ((double) v[k] - ref[k]));
            CHECK (std::abs ((double) v[k] - ref[k]) <= 1e-6);
            ab += (double) v[k] * ref[k];
            aa += (double) v[k] * v[k];
        }
        const double cos = ab / std::sqrt (aa * norm);
        worstCos = std::min (worstCos, cos);
        CHECK (cos >= 1.0 - 1e-9);
        ++compared;
    }
    CHECK (compared == (int) fx["items"].members().size());
    std::printf ("spectral summary parity: %d signals, largest component difference %.3g, smallest cosine 1 - %.3g\n", compared, worst, 1.0 - worstCos);
}

TEST_CASE ("spectral summary: gain does not change it; another sound does", "[similarity][spectral]")
{
    const auto fx = svtest::loadFixture ("spectral_summary_parity.json");
    const auto signals = svtest::paritySignals (fx);
    auto vec = [&] (const char* name)
    {
        const auto m = monoOf (signals.at (name));
        return spectralSummaryMono (m.data(), (std::int64_t) m.size(), signals.at (name).sampleRate);
    };
    auto dotOf = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        double s = 0.0;
        for (std::size_t k = 0; k < a.size(); ++k)
            s += (double) a[k] * b[k];
        return s;
    };
    const auto kick = vec ("kick"), kickGain = vec ("kick_gain"), chord = vec ("chord"), hat = vec ("hat");
    CHECK (dotOf (kick, kickGain) > 0.9999);     // the overall level is removed
    CHECK (dotOf (kick, chord) < dotOf (kick, kickGain));
    CHECK (dotOf (kick, hat) < dotOf (kick, kickGain));
    CHECK (spectralSummaryMono (nullptr, 0, 44100).empty());
}

TEST_CASE ("similarity features: one read of a C1 source gives exactly each method's own result", "[similarity][features]")
{
    const auto fx = svtest::loadFixture ("spectral_summary_parity.json");
    const auto signals = svtest::paritySignals (fx);
    for (const char* name : { "kick", "chord", "hat", "tone_22k", "tone_long", "chord_48k", "silence" })
    {
        INFO (name);
        const auto& sig = signals.at (name);
        svtest::MemoryPcmSource src (sig.interleaved, sig.channels, sig.sampleRate);
        auto f = computeSimilarityFeatures (src);
        REQUIRE (f.ok());
        CHECK (f->sampleRate == sig.sampleRate);
        CHECK (f->channels == sig.channels);
        CHECK (f->frames == (std::int64_t) sig.frames());
        // 13 s source: only the first 11 s are read
        CHECK (src.furthest.load() == std::min<std::int64_t> ((std::int64_t) sig.frames(), std::llround (11.0 * sig.sampleRate)));
        const auto whole = fingerprint (sig.interleaved.data(), (std::int64_t) sig.frames(), sig.channels, (double) sig.sampleRate);
        CHECK (f->fingerprint.rows == whole.rows);
        CHECK (f->fingerprint.frames == whole.frames);
        CHECK (f->fingerprint.sign == whole.sign);
        CHECK (f->fingerprint.mask == whole.mask);
        CHECK (f->fingerprint.durationSeconds == whole.durationSeconds);
        const auto mono = monoOf (sig);
        CHECK (f->spectral == spectralSummaryMono (mono.data(), (std::int64_t) mono.size(), sig.sampleRate));
        svtest::MemoryPcmSource again (sig.interleaved, sig.channels, sig.sampleRate);
        auto inv = pitchInvariantSummary (again);
        REQUIRE (inv.ok());
        if (std::string (name) == "silence")
        {
            CHECK (f->spectral.empty());
            CHECK (f->pitchInvariant.empty());
        }
        else
            CHECK (f->pitchInvariant == *inv);
    }
    svtest::MemoryPcmSource empty (std::vector<float> {}, 1, 44100.0);
    CHECK_FALSE (computeSimilarityFeatures (empty).ok());
}

TEST_CASE ("fingerprint cache format SVFP 1: a decoded fingerprint compares exactly like the original", "[similarity][features][fingerprint]")
{
    const auto fx = svtest::loadFixture ("spectral_summary_parity.json");
    const auto signals = svtest::paritySignals (fx);
    std::map<std::string, Fingerprint> fps;
    for (const auto& [name, sig] : signals)
        fps[name] = fingerprint (sig.interleaved.data(), (std::int64_t) sig.frames(), sig.channels, (double) sig.sampleRate);
    std::size_t packed = 0, stored = 0;
    for (const auto& [name, fp] : fps)
    {
        INFO (name);
        const auto bytes = encodeFingerprint (fp);
        auto back = decodeFingerprint (bytes.data(), bytes.size());
        REQUIRE (back.ok());
        CHECK (back->params == fp.params);
        CHECK (back->rows == fp.rows);
        CHECK (back->frames == fp.frames);
        CHECK (back->mask == fp.mask);
        CHECK (back->durationSeconds == fp.durationSeconds);
        CHECK (back->maskedCells() == fp.maskedCells());
        for (const auto& [other, ofp] : fps)
            CHECK (sameMatches (fp, *back, ofp));
        packed += fp.packedBytes();
        stored += bytes.size();
        // damage is refused
        auto broken = bytes;
        broken[broken.size() / 2] ^= 0x10;
        CHECK_FALSE (decodeFingerprint (broken.data(), broken.size()).ok());
        CHECK_FALSE (decodeFingerprint (bytes.data(), bytes.size() - 1).ok());
    }
    CHECK (stored < packed);
    std::printf ("SVFP 1: %zu bytes for %zu fingerprints (packed sign and mask: %zu bytes)\n", stored, fps.size(), packed);
}
