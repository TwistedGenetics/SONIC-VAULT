#!/bin/bash
# Smoke run of Stream E's reference-Mac benchmark package (part A), non-interactive, for a macOS CI job
# or an engineer's Mac. Runs "Run Similarity Benchmark.command" with SV_SMOKE=1 (20,000 generated
# vectors, no 1M stage, output under build/similarity-benchmark-smoke/, nothing opened), then checks that
# every expected result file exists, is valid JSON and holds the four indexes. Exits non-zero on any
# failure. Generated data only; reads no library or database.
#
#   tools/ci/reference-mac-smoke.sh            # uses build/macos-arm64 (configured if absent)
#   SV_BUILD_DIR=build/x SV_PRESET=p tools/ci/reference-mac-smoke.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SCRIPT="$ROOT/prototypes/similarity/reference-mac/Run Similarity Benchmark.command"
SMOKE_ROOT="$ROOT/build/similarity-benchmark-smoke"

before=$(ls -1 "$SMOKE_ROOT" 2>/dev/null | grep -v '^data-' | sort | tail -1 || true)
SV_SMOKE=1 bash "$SCRIPT" < /dev/null
out=$(ls -1d "$SMOKE_ROOT"/2* 2>/dev/null | sort | tail -1 || true)
if [ -z "$out" ] || [ "$(basename "$out")" = "$before" ]; then
    echo "reference-mac-smoke: FAIL: no new results folder under $SMOKE_ROOT"
    exit 1
fi

fail=0
check() {
    local f="$out/$1" want=$2
    if [ ! -s "$f" ]; then echo "reference-mac-smoke: FAIL: missing or empty $1"; fail=1; return; fi
    if ! python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$f" 2>/dev/null; then
        echo "reference-mac-smoke: FAIL: $1 is not valid JSON"; fail=1; return
    fi
    for key in $want; do
        grep -q "$key" "$f" || { echo "reference-mac-smoke: FAIL: $1 lacks $key"; fail=1; }
    done
}
check machine.json '"git_commit" "smoke": true'
check generate-20000.json '"sv-e-cpp-space/1" "sv-e-bench-vectors/1"'
check compare-20000.json '"exact_f16" "ivf_flat_f16" "ivf_pq64_rerank500" "hnsw_f16" "persistence" "incremental"'
grep -q 'Finished' "$out/log.txt" || { echo "reference-mac-smoke: FAIL: the run did not finish"; fail=1; }
if [ -d "$SMOKE_ROOT/data-$(basename "$out")" ]; then echo "reference-mac-smoke: FAIL: working files were left behind"; fail=1; fi
if [ "$fail" = 0 ]; then echo "reference-mac-smoke: PASS ($out)"; fi
exit $fail
