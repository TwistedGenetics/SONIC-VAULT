#!/usr/bin/env bash
# The builds of docs/research/editor/AKAI-CHAIN-CRITERIA-1.md. build_chain.sh OUTDIR R8BRAIN XXHASH [ARMDIR]     (ARMDIR as in build_ties.sh)
# Every build compiles the app's own sv_core (three files), sv_recipe, sv_dsp and sv_render (without Renderer.cpp, Encode.cpp and PeakReport.cpp).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../../.." && pwd); out=$1; r8b=$2; xxh=$3; arm=${4:-}; m=$root/modules
mkdir -p "$out"; : > "$out/builds.txt"
src=("$here/chain_runs.cpp" "$m"/sv_render/src/{Render,TimeStage,FilterStage,TransientStage,SliceStage}.cpp "$m"/sv_dsp/src/*.cpp "$m"/sv_recipe/src/*.cpp "$m"/sv_core/src/{Hash,Json,Util}.cpp)
inc=(); for d in "$m"/*/include; do inc+=("-I$d"); done
# make NAME GROUP RUN FIRST COMPILER FLAGS...   FIRST: "engine" links the app's other user of r8brain (sv_engine/ClipLoader.cpp), compiled with
# the project's flags for sv_engine, that is without -ffp-contract=off, in front of the rest: the order of the app's own link line.
make() {
  local name=$1 group=$2 run=$3 first=$4 cxx=$5; shift 5; local o=$out/$name.o link=(); rm -rf "$o"; mkdir -p "$o"
  printf '%s\n' "${src[@]}" | xargs -P2 -I{} sh -c 'cxx=$1; o=$2; f=$3; shift 3; exec "$cxx" -std=c++20 -DNDEBUG "$@" -c "$f" -o "$o/$(basename "$f" .cpp).o"' _ "$cxx" "$o" {} "$@" "${inc[@]}" -isystem "$r8b" -isystem "$xxh"
  if [ -n "$first" ]; then
    local repair=(); [ "$first" = engine-repaired ] && repair=("$off")
    "$cxx" -std=c++20 -DNDEBUG -O2 "${extra[@]}" "${repair[@]}" "${inc[@]}" -isystem "$r8b" -c "$m/sv_engine/src/ClipLoader.cpp" -o "$o/first.obj"; link=("$o/first.obj" -Wl,--unresolved-symbols=ignore-all)
  fi
  "$cxx" "$@" "${link[@]}" "$o"/*.o -o "$out/$name" -lpthread; rm -rf "$o"
  printf '%s\t%s\t%s\n' "$name" "$group" "${run:+$run }$out/$name" >> "$out/builds.txt"
}
off=-ffp-contract=off; extra=()
# Added after the first results, for K3 only: x86-64 with FMA stands for a machine that fuses. "engine-repaired" is ClipLoader.cpp WITH the flag.
if [ -n "${REPAIR:-}" ]; then
  extra=(-mfma)
  make x64-gcc-O2 app "" "" g++ -O2 $off
  make x64-gcc-O2-mfma app "" "" g++ -O2 -mfma $off
  make x64-gcc-O2-mfma-app-link reported "" engine g++ -O2 -mfma $off
  make x64-gcc-O2-mfma-app-link-repaired link "" engine-repaired g++ -O2 -mfma $off
  exit 0
fi
make x64-gcc-O2 app "" "" g++ -O2 $off
make x64-gcc-O0 app "" "" g++ -O0 $off
make x64-gcc-O3 app "" "" g++ -O3 $off
make x64-gcc-O3-native app "" "" g++ -O3 -march=native $off
make x64-clang-O2 app "" "" clang++ -O2 $off
make x64-clang-O3-native app "" "" clang++ -O3 -march=native $off
# D-73 (ADR-0045): APPLINK names programs that CMake built with the project's own rules and the app's own link (target sv_akai_chain_app_link), one
# "NAME PATH" a line, arm64-... ones run under QEMU. They are group "link" (K3); the hand-made link orders below, WITHOUT the flag, are then
# group "before": they show that the runs still see the fault.
link=link
if [ -n "${APPLINK:-}" ]; then
  link=before
  while read -r name path; do
    run=; case "$name" in arm64-*) run="$arm/root/usr/bin/qemu-aarch64-static ";; esac
    printf '%s\tlink\t%s\n' "$name" "$run$path" >> "$out/builds.txt"
  done < "$APPLINK"
fi
printf '%s\t%s\t%s\n' x64-gcc-O2-other-maths maths "env GLIBC_TUNABLES=glibc.cpu.hwcaps=-FMA,-FMA4,-AVX2 $out/x64-gcc-O2" >> "$out/builds.txt"
make x64-gcc-O2-app-link "$link" "" engine g++ -O2 $off
make x64-gcc-O2-fma fused "" "" g++ -O2 -mfma -ffp-contract=fast
if [ -n "$arm" ]; then
  q=$arm/root/usr/bin/qemu-aarch64-static
  make arm64-gcc-O2 app "$q" "" "$arm/gxx.sh" -O2 $off
  make arm64-clang-O2 app "$q" "" "$arm/clangxx.sh" -O2 $off
  make arm64-gcc-O2-app-link $link "$q" engine "$arm/gxx.sh" -O2 $off
  make arm64-clang-O2-app-link $link "$q" engine "$arm/clangxx.sh" -O2 $off
  make arm64-gcc-O2-default fused "$q" "" "$arm/gxx.sh" -O2
  make arm64-clang-O2-default fused "$q" "" "$arm/clangxx.sh" -O2
fi
cat "$out/builds.txt"
