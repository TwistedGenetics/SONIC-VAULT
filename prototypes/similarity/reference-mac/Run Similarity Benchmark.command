#!/bin/bash
# Sonic Vault: similarity-index benchmark, part A (generated vectors only).
# Double-click in Finder to run. It reads none of your samples, libraries or databases, sends nothing
# anywhere, and writes only to build/ inside this checkout and to one results folder on your Desktop.
# What it does and records: README.md next to this file.
#
# Smoke mode, for CI and engineers (never the owner): SV_SMOKE=1 runs 20,000 vectors only, no 1M stage,
# writes everything under build/similarity-benchmark-smoke/ instead of the Desktop, opens nothing, and
# exits non-zero on any failure (tools/ci/reference-mac-smoke.sh). SV_BUILD_DIR and SV_PRESET choose the
# build folder and the CMake preset used when it has to be configured (defaults build/macos-arm64 and
# macos-arm64).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
STAMP="$(date +%Y%m%d-%H%M%S)"
SMOKE="${SV_SMOKE:-0}"
PRESET="${SV_PRESET:-macos-arm64}"
BUILD="${SV_BUILD_DIR:-$ROOT/build/$PRESET}"
if [ "$SMOKE" = 1 ]; then
    OUT="$ROOT/build/similarity-benchmark-smoke/$STAMP"
    WORK="$ROOT/build/similarity-benchmark-smoke/data-$STAMP"
else
    OUT="$HOME/Desktop/SonicVault-similarity-benchmark-$STAMP"
    WORK="$ROOT/build/similarity-benchmark-data"
fi
mkdir -p "$OUT" "$WORK"
exec > >(tee -a "$OUT/log.txt") 2>&1

finish() {
    rm -rf "$WORK"
    echo
    echo "Results: $OUT"
    if [ "$SMOKE" != 1 ] && command -v open >/dev/null 2>&1; then open "$OUT" || true; fi
}
trap 'status=$?; echo; echo "Stopped before the end (status $status). The results so far are kept."; finish; exit $status' ERR INT TERM

echo "Sonic Vault similarity benchmark, part A (generated vectors only), started $(date)"
[ "$SMOKE" = 1 ] && echo "SMOKE MODE: 20,000 vectors only, for checking the package; not a measurement."
echo "Nothing of yours is read. Results go to: $OUT"
echo

# Keep the Mac awake while this runs (released when the script ends).
if [ "$SMOKE" != 1 ] && command -v caffeinate >/dev/null 2>&1; then caffeinate -dimsu -w $$ & fi

# A sysctl value, or the fallback where the key does not exist (other systems, older Macs).
sysval() { sysctl -n "$1" 2>/dev/null || echo "$2"; }

COMMIT="$(git -C "$ROOT" rev-parse HEAD)"
CLEAN=true
if [ -n "$(git -C "$ROOT" status --porcelain)" ]; then CLEAN=false; fi
MEM=$(sysval hw.memsize 0)
FREE_KB=$(df -k "$ROOT" | awk 'NR==2 {print $4}')
POWER="unknown"
if command -v pmset >/dev/null 2>&1; then POWER="$(pmset -g batt | head -1 | sed -e "s/.*'\(.*\)'.*/\1/")"; fi
OSVER="$(sw_vers -productVersion 2>/dev/null || uname -sr)"

# 1. The machine (no serial number, no user or host name).
cat > "$OUT/machine.json" <<JSON
{
  "smoke": $([ "$SMOKE" = 1 ] && echo true || echo false),
  "model": "$(sysval hw.model unknown)",
  "chip": "$(sysval machdep.cpu.brand_string unknown)",
  "memory_bytes": $MEM,
  "logical_cpus": $(sysval hw.ncpu null),
  "performance_cores": $(sysval hw.perflevel0.physicalcpu null),
  "efficiency_cores": $(sysval hw.perflevel1.physicalcpu null),
  "os": "$OSVER",
  "power_source": "$POWER",
  "git_commit": "$COMMIT",
  "git_tree_clean": $CLEAN,
  "cmake": "$(cmake --version | head -1)",
  "compiler": "$(c++ --version | head -1)",
  "free_disk_kb_at_start": $FREE_KB,
  "started": "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
}
JSON
echo "Machine recorded."

if [ "$FREE_KB" -lt 4000000 ]; then
    echo "Fewer than 4 GB free on the disk of this checkout; the benchmark needs about 3 GB while it runs. Stopping."
    exit 1
fi

# 2. The benchmark program (built in the usual build folder; the first configure, if none exists yet,
#    downloads the project's pinned source dependencies).
if [ ! -f "$BUILD/CMakeCache.txt" ]; then
    echo "No build folder yet: configuring one (first time only)."
    (cd "$ROOT" && cmake --preset "$PRESET")
fi
cmake --build "$BUILD" --target sv_similarity_bench
BENCH="$BUILD/tests/sv_similarity_bench"
[ -x "$BENCH" ] || { echo "The benchmark program was not built: $BENCH"; exit 1; }

# 3. The stages. Each writes its own files, so a stop keeps every finished stage.
stage() {
    local n=$1 repeats=$2 builds=$3 incremental=$4
    echo
    echo "== $n generated vectors: generating them and their exact answers ($(date +%H:%M))"
    "$BENCH" generate --out "$WORK/vec-$n" --n "$n" --commit "$COMMIT" > "$OUT/generate-$n.json"
    echo "== $n generated vectors: exact search, IVF-Flat, IVF-PQ and HNSW ($(date +%H:%M))"
    "$BENCH" compare --dir "$WORK/vec-$n" --n "$n" --dim 512 --repeats "$repeats" --build-repeats "$builds" \
        --train 100000 --incremental "$incremental" --work "$WORK" --commit "$COMMIT" --out "$OUT/compare-$n.json"
    rm -rf "$WORK/vec-$n"
}
if [ "$SMOKE" = 1 ]; then
    stage 20000 1 1 2000
else
    stage 100000 5 2 10000
    if [ "$MEM" -ge 12000000000 ]; then
        stage 1000000 3 1 10000
    else
        echo "Less than 12 GB of memory: the 1,000,000-vector stage is skipped (noted in log.txt)."
    fi
fi

echo
echo "Finished $(date)."
trap - ERR INT TERM
finish
