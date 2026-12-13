#include "sv/similarity/PitchVariant.h"

#include "Numerics.h"
#include "PcmRead.h"
#include "sv/similarity/PitchInvariant.h"   // pitchinv::analysisSignal: the same 22,050 Hz float32 signal

#include <CDSPResampler.h>                   // r8brain-free-src 7.7 (MIT), header-only, in the tree

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace sv::similarity {

namespace {

using P = PitchVariantParams;

struct Stats
{
    double mean = 0.0, sd = 0.0;
};

Stats stats (const double* x, std::size_t n)
{
    Stats s;
    for (std::size_t k = 0; k < n; ++k)
        s.mean += x[k];
    s.mean /= (double) n;
    double v = 0.0;
    for (std::size_t k = 0; k < n; ++k)
        v += (x[k] - s.mean) * (x[k] - s.mean);
    s.sd = std::sqrt (v / (double) n);          // numpy std, ddof = 0
    return s;
}

/** np.mean((u - mu) * (v - mv)) / (su * sv), or nullopt when either deviation is 0. */
std::optional<double> pearson (const double* u, const double* v, std::size_t n)
{
    const auto su = stats (u, n), sv = stats (v, n);
    if (! (su.sd > 0.0 && sv.sd > 0.0))
        return std::nullopt;
    double c = 0.0;
    for (std::size_t k = 0; k < n; ++k)
        c += (u[k] - su.mean) * (v[k] - sv.mean);
    return (c / (double) n) / (su.sd * sv.sd);
}

} // namespace

namespace pitchvar {

Fingerprint restoredFingerprint (const std::vector<float>& analysis, double r, Restorer restorer, std::int64_t* upOut, std::int64_t* downOut)
{
    const FpParams fp;
    std::vector<double> y (analysis.begin(), analysis.end());
    const double factor = (double) fp.sampleRate * r / (double) P::storeRate;
    std::vector<double> sig;
    std::int64_t up = 0, down = 0;
    if (restorer == Restorer::polyphase)
    {
        std::tie (up, down) = limitDenominatorReal (factor, P::restoreMaxDenominator);
        sig = up == down ? y : resamplePoly (y, up, down);
    }
    else if (factor == 1.0 || y.empty())
        sig = y;
    else
    {
        const int n = (int) y.size();
        const int outLen = (int) std::ceil ((double) n * factor);
        sig.assign ((std::size_t) outLen, 0.0);
        r8b::CDSPResampler24 rs ((double) P::storeRate / r, (double) fp.sampleRate, (int) std::min<std::int64_t> (n, P::readBlockFrames));
        rs.oneshot (y.data(), n, sig.data(), outLen);
    }
    if (upOut != nullptr) *upOut = up;
    if (downOut != nullptr) *downOut = down;
    const auto limit = (std::size_t) std::llround (fp.maxSeconds * fp.sampleRate);
    if (sig.size() > limit)
        sig.resize (limit);
    return fingerprintMono (sig.data(), (std::int64_t) sig.size(), fp.sampleRate, fp);
}

Fingerprint warpFrames (const Fingerprint& fp, double factor)
{
    const int m = (int) std::floor ((double) (fp.frames - 1) / factor) + 1;
    Fingerprint out;
    out.params = fp.params;
    out.rows = fp.rows;
    out.frames = m;
    out.wordsPerFrame = fp.wordsPerFrame;
    out.durationSeconds = fp.durationSeconds / factor;
    out.sign.resize ((std::size_t) m * (std::size_t) fp.wordsPerFrame);
    out.mask.resize (out.sign.size());
    for (int i = 0; i < m; ++i)
    {
        const int src = (int) std::min<double> (std::nearbyint ((double) i * factor), (double) (fp.frames - 1));   // np.rint: ties to even
        for (int w = 0; w < fp.wordsPerFrame; ++w)
        {
            out.sign[(std::size_t) i * fp.wordsPerFrame + (std::size_t) w] = fp.sign[(std::size_t) src * fp.wordsPerFrame + (std::size_t) w];
            out.mask[(std::size_t) i * fp.wordsPerFrame + (std::size_t) w] = fp.mask[(std::size_t) src * fp.wordsPerFrame + (std::size_t) w];
        }
    }
    return out;
}

std::vector<std::pair<double, std::string>> shiftCandidates (const PitchVariantItem& a, const PitchVariantItem& b)
{
    const auto& La = a.logSpectrum;
    const auto& Lb = b.logSpectrum;
    const double steps = P::stepsPerOctave / 12.0;
    const int smax = (int) std::ceil (P::maxShiftSemitones * steps);
    const int count = 2 * smax + 1;
    const int n = (int) La.size();
    std::vector<double> corr ((std::size_t) count, -std::numeric_limits<double>::infinity());
    for (int i = 0; i < count; ++i)
    {
        const int s = i - smax;                       // Lb[k + s] ~ La[k]
        const int lo = std::max (0, -s), hi = std::min (n, n - s);
        if (hi - lo < 2 * P::stepsPerOctave)
            continue;
        if (const auto c = pearson (La.data() + lo, Lb.data() + lo + s, (std::size_t) (hi - lo)))
            corr[(std::size_t) i] = *c;
    }
    std::vector<int> peaks;
    for (int i = 1; i < count - 1; ++i)
        if (std::isfinite (corr[(std::size_t) i]) && corr[(std::size_t) i] >= corr[(std::size_t) i - 1] && corr[(std::size_t) i] >= corr[(std::size_t) i + 1])
            peaks.push_back (i);
    std::stable_sort (peaks.begin(), peaks.end(), [&] (int x, int y) { return corr[(std::size_t) x] > corr[(std::size_t) y]; });
    std::vector<std::pair<double, std::string>> out;
    for (int i : peaks)
    {
        const double c0 = corr[(std::size_t) i - 1], c1 = corr[(std::size_t) i], c2 = corr[(std::size_t) i + 1];
        const double den = c0 - 2 * c1 + c2;
        const double d = (std::isfinite (den) && den < 0) ? 0.5 * (c0 - c2) / den : 0.0;
        const double st = ((double) (i - smax) + std::clamp (d, -0.5, 0.5)) / steps;
        if (std::abs (st) >= P::minShiftSemitones && std::abs (st) <= P::maxShiftSemitones)
            out.emplace_back (st, "spectrum");
        if ((int) out.size() == P::spectralCandidates)
            break;
    }
    if (b.durationSeconds > 0)
    {
        const double st = 12.0 * std::log2 (a.durationSeconds / b.durationSeconds);
        if (std::abs (st) >= P::minShiftSemitones && std::abs (st) <= P::maxShiftSemitones)
            out.emplace_back (st, "duration");
    }
    return out;
}

double spectralCorrelation (const PitchVariantItem& a, const PitchVariantItem& b, double semitones)
{
    const auto& La = a.logSpectrum;
    const auto& Lb = b.logSpectrum;
    const std::size_t n = La.size();
    std::vector<double> k (n);
    for (std::size_t j = 0; j < n; ++j)
        k[j] = (double) j;
    std::vector<double> u, v;
    for (std::size_t j = 0; j < n; ++j)
    {
        const double kb = (double) j + semitones * P::stepsPerOctave / 12.0;
        if (kb >= 0.0 && kb <= (double) (n - 1))
        {
            u.push_back (La[j]);
            v.push_back (detail::interp (kb, k, Lb));
        }
    }
    if (u.size() < (std::size_t) (2 * P::stepsPerOctave))
        return -1.0;
    const auto c = pearson (u.data(), v.data(), u.size());
    return c ? *c : -1.0;
}

std::string likelyMode (const PitchVariantItem& a, const PitchVariantItem& b, double semitones)
{
    if (a.durationSeconds <= 0 || b.durationSeconds <= 0)
        return "unknown";
    const double d = 12.0 * std::log2 (a.durationSeconds / b.durationSeconds);
    if (std::abs (d - semitones) <= P::modeToleranceSemitones)
        return "varispeed";
    if (std::abs (d) <= P::modeToleranceSemitones)
        return "keep_duration";
    return "unknown";
}

} // namespace pitchvar

Result<PitchVariantItem> preparePitchVariantItem (const contracts::PcmSource& source, Restorer restorer)
{
    auto read = detail::readMonoPrefix (source, P::maxSeconds, P::readBlockFrames);
    if (! read)
        return read.error();
    PitchVariantItem it;
    it.restorer = restorer;
    it.durationSeconds = (double) read->totalFrames / (double) read->sampleRate;
    it.analysis = pitchinv::analysisSignal (read->mono, read->sampleRate);
    it.fingerprint = pitchvar::restoredFingerprint (it.analysis, 1.0, restorer);
    it.logSpectrum = detail::logBandSpectrum (it.analysis, P::storeRate, P::logFmin, P::logFmax, P::stepsPerOctave, P::clampDb);
    return it;
}

double PitchVariantMatch::effective() const
{
    return (std::abs (semitones) >= P::minShiftSemitones && score > unshifted) ? score : 0.0;
}

double PitchVariantMatch::effectiveV02() const
{
    // The same expression as pitch_variants.effective_v02, so both languages decide a margin alike.
    return (std::abs (semitones) >= P::minShiftSemitones && score - unshifted >= PitchVariantParamsV02::tieMargin) ? score : 0.0;
}

const char* pitchVariantMethod (PitchVariantVersion v) noexcept
{
    return v == PitchVariantVersion::v02 ? PitchVariantParamsV02::method : PitchVariantParams::method;
}

PitchVariantMatch verifyPitchVariant (const PitchVariantItem& a, const PitchVariantItem& b)
{
    if (a.restorer != b.restorer)
        throw std::invalid_argument ("verifyPitchVariant: items prepared with different restorers are never compared");
    const auto cands = pitchvar::shiftCandidates (a, b);
    PitchVariantMatch best;
    best.candidates = (int) cands.size();
    int kept = 0;
    for (const auto& [st, src] : cands)
    {
        PitchVariantCandidate c;
        c.semitones = st;
        c.source = src;
        c.rho = pitchvar::spectralCorrelation (a, b, st);
        c.kept = c.rho >= P::rhoMin;
        if (c.kept)
        {
            ++kept;
            const double r = std::pow (2.0, st / 12.0);
            const auto fb = pitchvar::restoredFingerprint (b.analysis, r, b.restorer, &c.up, &c.down);
            c.restoredFrames = fb.frames;
            const auto warped = pitchvar::warpFrames (fb, r);
            const std::pair<const char*, const Fingerprint*> hyps[] = { { "varispeed", &fb }, { "keep_duration", &warped } };
            for (const auto& [hyp, f] : hyps)
            {
                const auto m = compare (a.fingerprint, *f);
                (std::string (hyp) == "varispeed" ? c.varispeedScore : c.keepDurationScore) = m.score;
                if (m.comparable && m.score > best.score)
                {
                    best.score = m.score;
                    best.semitones = st;
                    best.mode = pitchvar::likelyMode (a, b, st);
                    best.matchedAs = hyp;
                    best.source = src;
                    best.rho = c.rho;
                }
            }
        }
        best.detail.push_back (std::move (c));
    }
    best.kept = kept;
    best.unshifted = compare (a.fingerprint, b.fingerprint).score;
    return best;
}

PitchRelation pitchRelation (const PitchVariantMatch& m, double threshold, PitchVariantVersion v)
{
    if (m.effective (v) < threshold || m.effective (v) <= 0.0)
        return PitchRelation::none;
    return m.mode == "varispeed" ? PitchRelation::repitchedCopy : PitchRelation::sameSoundOtherNote;
}

const char* pitchRelationLabel (PitchRelation r) noexcept
{
    switch (r)
    {
        case PitchRelation::repitchedCopy: return "Repitched copy";
        case PitchRelation::sameSoundOtherNote: return "Same sound, other note";
        case PitchRelation::none: break;
    }
    return "";
}

const char* pitchRelationId (PitchRelation r) noexcept
{
    switch (r)
    {
        case PitchRelation::repitchedCopy: return "repitched_copy";
        case PitchRelation::sameSoundOtherNote: return "same_sound_other_note";
        case PitchRelation::none: break;
    }
    return "none";
}

std::optional<PitchVariantSuggestion> pitchVariantSuggestion (const PitchVariantMatch& m, double threshold, PitchVariantVersion v)
{
    if (m.effective (v) < threshold || m.effective (v) <= 0.0)
        return std::nullopt;
    PitchVariantSuggestion s;
    s.methodVersion = pitchVariantMethod (v);
    s.relation = pitchRelation (m, threshold, v);
    s.score = m.score;
    s.semitones = m.semitones;
    s.mode = m.mode;
    s.threshold = threshold;
    return s;
}

} // namespace sv::similarity
