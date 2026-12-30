#!/usr/bin/env bash
# The builds of docs/research/editor/AKAI-TIE-CRITERIA-1.md section 4. build_ties.sh OUTDIR [ARMDIR]
# ARMDIR holds gxx.sh and clangxx.sh (cross-compilers for arm64, static) and root/usr/bin/qemu-aarch64-static; without it the arm64 rows are left out.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../../.." && pwd); out=$1; arm=${2:-}
mkdir -p "$out"; : > "$out/builds.txt"
src=("$here/tie_runs.cpp" "$here/AkaiStretch2.cpp" "$root/modules/sv_dsp/src/AkaiStretch.cpp")
make() { local name=$1 group=$2 run=$3 cxx=$4; shift 4; "$cxx" -std=c++20 -DNDEBUG -I"$here" -I"$root/modules/sv_dsp/include" "$@" "${src[@]}" -o "$out/$name"; printf '%s\t%s\t%s\n' "$name" "$group" "${run:+$run }$out/$name" >> "$out/builds.txt"; }
off=-ffp-contract=off
make x64-gcc-O2 app "" g++ -O2 $off
make x64-gcc-O0 app "" g++ -O0 $off
make x64-gcc-O3 app "" g++ -O3 $off
make x64-gcc-O3-native app "" g++ -O3 -march=native $off
make x64-clang-O2 app "" clang++ -O2 $off
make x64-clang-O3-native app "" clang++ -O3 -march=native $off
make x64-gcc-O2-fma fused "" g++ -O2 -mfma -ffp-contract=fast
make x64-clang-O2-fma fused "" clang++ -O2 -mfma -ffp-contract=fast
make x64-gcc-O3-native-fma fused "" g++ -O3 -march=native -ffp-contract=fast
make x64-gcc-fastmath other "" g++ -O3 -march=native -ffast-math
make x64-gcc-x87 other "" g++ -O2 -mfpmath=387 $off
if [ -n "$arm" ]; then
  q=$arm/root/usr/bin/qemu-aarch64-static
  make arm64-gcc-O2 app "$q" "$arm/gxx.sh" -O2 $off
  make arm64-clang-O2 app "$q" "$arm/clangxx.sh" -O2 $off
  make arm64-gcc-O2-default fused "$q" "$arm/gxx.sh" -O2
  make arm64-clang-O2-default fused "$q" "$arm/clangxx.sh" -O2
fi
cat "$out/builds.txt"
