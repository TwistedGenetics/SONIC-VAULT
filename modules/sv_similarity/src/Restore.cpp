#include "Restore.h"

#include <CDSPResampler.h>                   // r8brain-free-src 7.7 (MIT), header-only, in the tree

#include <algorithm>

namespace sv::similarity::detail {

std::vector<double> resampleR8brain (const std::vector<double>& y, double fromRate, double toRate, int outLength, int maxBlock)
{
    std::vector<double> out ((std::size_t) outLength, 0.0);
    const int n = (int) y.size();
    r8b::CDSPResampler24 rs (fromRate, toRate, std::min (n, maxBlock));
    rs.oneshot (y.data(), n, out.data(), outLength);
    return out;
}

} // namespace sv::similarity::detail
