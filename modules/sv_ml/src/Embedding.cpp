// Contract C2 helpers (embedding/1.0). Stream D, phase-4/ai-dsp.
#include "sv/ml/Embedding.h"
#include <cmath>
#include <limits>

namespace sv::ml {

std::string makeInputHash (std::string_view contentHash, std::string_view preprocessingVersion)
{
    std::string s (contentHash);
    s += '/';
    s += preprocessingVersion;
    return s;
}

std::string_view preprocessingOf (std::string_view inputHash)
{
    const auto slash = inputHash.find ('/');
    if (slash == std::string_view::npos) return {};
    return inputHash.substr (slash + 1);
}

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

bool comparable (const Embedding& a, const Embedding& b)
{
    const auto pa = preprocessingOf (a.inputHash), pb = preprocessingOf (b.inputHash);
    return a.model == b.model && ! pa.empty() && pa == pb;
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
    const auto slash = e.inputHash.find ('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= e.inputHash.size())
        return "inputHash is not <content hash>/<preprocessing version>";
    return {};
}

} // namespace sv::ml
