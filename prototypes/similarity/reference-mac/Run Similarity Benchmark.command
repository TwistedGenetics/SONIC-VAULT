#!/bin/bash
# Sonic Vault: similarity-index benchmark, part A (generated vectors only).
# Double-click in Finder to run. It reads none of your samples, libraries or databases, sends nothing
# anywhere, and writes only to build/ inside this checkout and to one results folder on your Desktop.
# What it does and records: README.md next to this file.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="$HOME/Desktop/SonicVault-similarity-benchmark-$STAMP"
WORK="$ROOT/build/similarity-benchmark-data"
BUILD="$ROOT/build/macos-arm64"
mkdir -p "$OUT" "$WORK"
exec > >(tee -a "$OUT/log.txt") 2>&1

finish() {
    rm -rf "$WORK"
    echo
    echo "Results: $OUT"
    open "$OUT" || true
}
trap 'echo; echo "Stopped before the end. The results so far are kept."; finish' ERR INT TERM

echo "Sonic Vault similarity benchmark, part A (generated vectors only), started $(date)"
echo "Nothing of yours is read. Results go to: $OUT"
echo

# Keep the Mac awake while this runs (released when the script ends).
caffeinate -dimsu -w $$ &

COMMIT="$(git -C "$ROOT" rev-parse HEAD)"
CLEAN=true
if [ -n "$(git -C "$ROOT" status --porcelain)" ]; then CLEAN=false; fi
MEM=$(sysctl -n hw.memsize)
FREE_KB=$(df -k "$ROOT" | awk 'NR==2 {print $4}')

# 1. The machine (no serial number, no user or host name).
cat > "$OUT/machine.json" <<JSON
{
  "model": "$(sysctl -n hw.model)",
  "chip": "$(sysctl -n machdep.cpu.brand_string)",
  "memory_bytes": $MEM,
  "logical_cpus": $(sysctl -n hw.ncpu),
  "performance_cores": $(sysctl -n hw.perflevel0.physicalcpu 2>/dev/null || echo null),
  "efficiency_cores": $(sysctl -n hw.perflevel1.physicalcpu 2>/dev/null || echo null),
  "macos": "$(sw_vers -productVersion)",
  "power_source": "$(pmset -g batt | head -1 | sed -e "s/.*'\(.*\)'.*/\1/")",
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

# 2. The benchmark program (built in your usual build folder; the first configure, if none exists yet,
#    downloads the project's pinned source dependencies).
if [ ! -f "$BUILD/CMakeCache.txt" ]; then
    echo "No build folder yet: configuring one (first time only)."
    (cd "$ROOT" && cmake --preset macos-arm64)
fi
cmake --build "$BUILD" --target sv_similarity_bench
BENCH="$BUILD/tests/sv_similarity_bench"

# 3. The stages. Each writes its own files, so a stop keeps every finished stage.
stage() {
    local n=$1 repeats=$2 builds=$3
    echo
    echo "== $n generated vectors: generating them and their exact answers ($(date +%H:%M))"
    "$BENCH" generate --out "$WORK/vec-$n" --n "$n" --commit "$COMMIT" > "$OUT/generate-$n.json"
    echo "== $n generated vectors: exact search, IVF-Flat, IVF-PQ and HNSW ($(date +%H:%M))"
    "$BENCH" compare --dir "$WORK/vec-$n" --n "$n" --dim 512 --repeats "$repeats" --build-repeats "$builds" \
        --train 100000 --incremental 10000 --work "$WORK" --commit "$COMMIT" --out "$OUT/compare-$n.json"
    rm -rf "$WORK/vec-$n"
}
stage 100000 5 2
if [ "$MEM" -ge 12000000000 ]; then
    stage 1000000 3 1
else
    echo "Less than 12 GB of memory: the 1,000,000-vector stage is skipped (noted in log.txt)."
fi

echo
echo "Finished $(date)."
trap - ERR INT TERM
finish
