#!/bin/sh
# D-59: makes the sounds, runs the app's width self-test on them and measures what the device got. Fails when any of the three does.
# usage: run_selftest.sh PYTHON SVAULT APP WORKDIR OUTDIR
PY="$1"; SVAULT="$2"; APP="$3"; WORK="$4"; OUT="$5"; HERE="$(cd "$(dirname "$0")" && pwd)"
export PYTHONDONTWRITEBYTECODE=1
set -e
rm -rf "$WORK"; mkdir -p "$WORK/data" "$OUT"
"$PY" "$HERE/make_width_audio.py" test "$WORK/lib"
"$SVAULT" --db "$WORK/data/library.sqlite" add-library "$WORK/lib"
"$SVAULT" --db "$WORK/data/library.sqlite" scan > /dev/null
set +e
bad=0
"$APP" --width-selftest "$OUT" --db "$WORK/data/library.sqlite" --peaks "$WORK/data/peaks.sqlite" || bad=1
"$PY" "$HERE/measure_width_output.py" "$OUT" "$WORK/lib" || bad=1
"$PY" "$HERE/measure_sweep.py" "$OUT" "$WORK/lib" || bad=1
exit $bad
