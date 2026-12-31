// The frames where the old generators cut a sound off, from the generator's own list of hits (BASELINE-RULES.md section 5). No detector, no method.
//   events SEED_DENSE TEMPO_OFFSET     one line a break of svtest::slicefit::dense: FRAME:SOUND,... (K kick, S snare or ghost, h hat, o open hat)
#include "../slicefit/HeldOutBreaks.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc != 3) return 2;
    for (const auto& b : svtest::slicefit::dense (std::strtoull (argv[1], nullptr, 10), std::strtod (argv[2], nullptr)))
    {
        std::vector<std::pair<std::int64_t, char>> cut;
        for (const auto& h : b.hits)
        {
            using svtest::breaks::Kind;
            const double seconds = h.kind == Kind::kick ? 0.45 : h.kind == Kind::openHat ? 0.40 : h.kind == Kind::hat ? 0.09 : 0.30;      // BreakGenerator.h, addHit
            if (const auto at = h.frame + (std::int64_t) (seconds * b.rate); at < (std::int64_t) b.pcm[0].size()) cut.push_back ({ at, h.kind == Kind::kick ? 'K' : h.kind == Kind::openHat ? 'o' : h.kind == Kind::hat ? 'h' : 'S' });
        }
        std::sort (cut.begin(), cut.end());
        for (std::size_t i = 0; i < cut.size(); ++i) std::printf ("%s%lld:%c", i ? "," : "", (long long) cut[i].first, cut[i].second);
        std::printf ("\n");
    }
    return 0;
}
