#!/bin/sh
# Final corrective cycle (SV-R39, SV-R40): runs two small programs against the waveform level code
# of an earlier commit (default cd65325d, the round 10 build) to show the defects this cycle
# corrects. Needs a C++20 compiler with AddressSanitizer. Builds in a temporary folder; changes
# nothing in the repository.
#   1. A column boundary off the block grid: a single-sample impulse also drawn in the neighbouring
#      column; values just under a quantisation step drawn outside their column.
#   2. A cache entry whose block count overflows its byte size: accepted by the decoder; drawing it
#      reads past the data (AddressSanitizer reports it).
# usage: tools/repro/sv_r39_r40_previous_build.sh [COMMIT]
set -e
COMMIT="${1:-cd65325d166b}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
W="$(mktemp -d)"
mkdir -p "$W/sv/waveform"
git -C "$ROOT" show "$COMMIT:modules/sv_waveform/include/sv/waveform/Levels.h" > "$W/sv/waveform/Levels.h"
git -C "$ROOT" show "$COMMIT:modules/sv_waveform/src/Levels.cpp" > "$W/Levels.cpp"
cat > "$W/precision.cpp" <<'CPP'
#include "sv/waveform/Levels.h"
#include <cstdio>
#include <vector>
namespace wf = sv::waveform;
int main()
{
    std::vector<float> x (10000, 0.0f);
    x[4100] = 0.9f; x[5899] = -0.8f;          // first frame of column 41, last frame of column 58
    wf::LevelBuilder b (1, 44100); b.add (x.data(), 10000);
    auto L = b.finish();
    std::vector<wf::Levels::Column> e;
    L.envelope (0, 10000, 100, 0, e);
    std::printf ("boundary: column 40 max %g (should be 0), column 59 min %g (should be 0)\n", e[40].max, e[59].min);
    std::vector<float> q;
    for (int k = 1; k < 2000; ++k) q.push_back ((float) ((k * 7 % 32000 - 0.0004) / 32767.0) * (k % 2 ? 1.0f : -1.0f));
    wf::LevelBuilder b2 (1, 44100); b2.add (q.data(), (std::int64_t) q.size());
    auto Q = b2.finish();
    std::vector<wf::Levels::Column> qe;
    Q.envelope (0, (std::int64_t) q.size(), (int) q.size(), 0, qe);
    int cut = 0;
    for (size_t f = 0; f < q.size(); ++f) cut += qe[f].min > q[f] || qe[f].max < q[f];
    std::printf ("quantisation: %d of %zu samples outside their own column (should be 0)\n", cut, q.size());
}
CPP
cat > "$W/overflow.cpp" <<'CPP'
#include "sv/waveform/Levels.h"
#include <cstdio>
#include <vector>
namespace wf = sv::waveform;
int main()
{
    std::vector<std::uint8_t> b;
    auto put = [&] (const void* p, size_t n) { b.insert (b.end(), (const std::uint8_t*) p, (const std::uint8_t*) p + n); };
    std::uint32_t magic = 0x46575653; std::uint8_t v = 1; std::int64_t frames = 1000; std::int32_t rate = 44100;
    std::uint8_t ch = 2, src = 2, nl = 1; float fs = 1.0f; std::int64_t bf = 1, blocks = (std::int64_t) 1 << 62;
    put (&magic, 4); put (&v, 1); put (&frames, 8); put (&rate, 4); put (&ch, 1); put (&src, 1); put (&fs, 4); put (&nl, 1); put (&bf, 8); put (&blocks, 8);
    auto L = wf::Levels::decode (b.data(), b.size());
    std::printf ("hostile entry: %s\n", L ? "accepted (should be rejected); drawing it next" : "rejected"); std::fflush (stdout);
    if (L) { std::vector<wf::Levels::Column> e; L->envelope (0, 1000, 10, 0, e); std::printf ("drawn: %g\n", e[0].max); }
}
CPP
c++ -std=c++20 -O1 -I"$W" "$W/precision.cpp" "$W/Levels.cpp" -o "$W/precision"
c++ -std=c++20 -O1 -g -fsanitize=address -I"$W" "$W/overflow.cpp" "$W/Levels.cpp" -o "$W/overflow"
echo "Waveform level code of $COMMIT:"
"$W/precision"
"$W/overflow" 2>&1 | head -6 || true
rm -rf "$W"
