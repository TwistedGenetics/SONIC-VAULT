#!/bin/sh
# D-62 (SV-BETA-002): the app's editor-entry self-test, then its captures and files measured outside the app. Fails when any of the three does.
# usage: run_entry_selftest.sh PYTHON APP OUTDIR
PY="$1"; APP="$2"; OUT="$3"; HERE="$(cd "$(dirname "$0")" && pwd)"; export PYTHONDONTWRITEBYTECODE=1; bad=0
mkdir -p "$OUT"
"$APP" --editor-entry-selftest "$OUT" || bad=1
"$PY" "$HERE/measure_entry.py" "$OUT" || bad=1
"$PY" "$HERE/measure_exports.py" "$OUT" "$OUT/library" --json "$OUT/exports.json" || bad=1
exit $bad
