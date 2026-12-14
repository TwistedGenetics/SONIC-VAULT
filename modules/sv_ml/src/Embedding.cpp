// sv_ml helpers for contract C2 (embedding/1.2): normalisation, cosine and the contract check. The
// inputHash helpers and comparable() are the contract's own (sv/contracts/Embedding.h). Stream D.
#include "sv/ml/Embedding.h"
#include <cmath>
#include <limits>

namespace sv::ml {

bool l2Normalise (std::vector<float>& v)
{
    if (v.empty()) return false;
    double sum = 0;
    for (float x : v)
    {
        if (! std::isfinite (x)) return false;
        sum += (double) x * (double) x;
    }
    if (! (sum > 0) || ! std::isfinite (sum)) return false;
    const double inv = 1.0 / std::sqrt (sum);
    for (float& x : v) x = (float) ((double) x * inv);
    return true;
}

double cosine (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size() || a.empty()) return std::numeric_limits<double>::quiet_NaN();
    double ab = 0, aa = 0, bb = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        ab += (double) a[i] * b[i];
        aa += (double) a[i] * a[i];
        bb += (double) b[i] * b[i];
    }
    if (! (aa > 0) || ! (bb > 0)) return std::numeric_limits<double>::quiet_NaN();
    return ab / std::sqrt (aa * bb);
}

static bool isLowerHex64 (const std::string& s)
{
    if (s.size() != 64) return false;
    for (char c : s)
        if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

std::string contractViolation (const Embedding& e, int dimension, double normTolerance)
{
    if (e.model.name.empty()) return "model name is empty";
    if (e.model.version.empty()) return "model version is empty";
    if (! isLowerHex64 (e.model.weightsSha256)) return "weightsSha256 is not 64 lower-case hex digits";
    if (dimension <= 0 || e.values.size() != (std::size_t) dimension)
        return "dimension " + std::to_string (e.values.size()) + " instead of " + std::to_string (dimension);
    double sum = 0;
    for (float x : e.values)
    {
        if (! std::isfinite (x)) return "a value is not finite";
        sum += (double) x * (double) x;
    }
    if (std::abs (std::sqrt (sum) - 1.0) > normTolerance) return "not L2-normalised (norm " + std::to_string (std::sqrt (sum)) + ")";
    if (! sv::contracts::isHashText (inputHashSource (e.inputHash)) || preprocessingOf (e.inputHash).empty())
        return "inputHash is not <pcmHash>/<preprocessing version> (pcmHash: xxh3-128:<32 lower-case hex>)";
    if (e.region && (e.region->start < 0 || e.region->frames <= 0))
        return "region must have start >= 0 and frames > 0";
    return {};
}

} // namespace sv::ml
