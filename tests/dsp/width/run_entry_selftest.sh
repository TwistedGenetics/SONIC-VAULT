#!/bin/sh
# D-62 (SV-BETA-002): the app's editor-entry self-test, then its captures and files measured outside the app. Fails when any of the three does.
# D-63: with DSP-Lab's bin directory as a fourth word it measures the levels too.
# usage: run_entry_selftest.sh PYTHON APP OUTDIR [DSPLAB_BIN]
PY="$1"; APP="$2"; OUT="$3"; HERE="$(cd "$(dirname "$0")" && pwd)"; export PYTHONDONTWRITEBYTECODE=1; bad=0
mkdir -p "$OUT"
"$PY" "$HERE/make_retest_sound.py" "$OUT/fixture" || bad=1
"$APP" --editor-entry-selftest "$OUT" || bad=1
"$PY" "$HERE/measure_entry.py" "$OUT" || bad=1
"$PY" "$HERE/measure_independent.py" "$OUT" "$OUT/fixture/SONIC-VAULT Width Test.wav" --json "$OUT/independent.json" ${4:+--dsp-lab-bin "$4"} || bad=1
"$PY" "$HERE/measure_exports.py" "$OUT" "$OUT/library" --json "$OUT/exports.json" || bad=1
exit $bad
