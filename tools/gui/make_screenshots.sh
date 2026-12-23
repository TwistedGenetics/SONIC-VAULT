#!/bin/sh
# Builds the showcase library (generated audio, names from the approved mockup), scans it with the
# real scanner, adds the demo collections and renders the main window in every browser view.
# usage: make_screenshots.sh SVAULT APP WORKDIR OUTDIR
set -e
SVAULT="$1"; APP="$2"; WORK="$3"; OUT="$4"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT"
"$SVAULT" gen-showcase "$WORK/Samples"
"$SVAULT" --db "$WORK/data/library.sqlite" add-library "$WORK/Samples" --name "Samples SSD"
"$SVAULT" --db "$WORK/data/library.sqlite" scan --threads 2
"$SVAULT" --db "$WORK/data/library.sqlite" seed-showcase
# D-61: the approved reference pictures show the window before Groups had an area of its own, so they are compared without it.
# The window as it is now is rendered beside them, in now/, until the owner has approved new references.
mkdir -p "$OUT/now"
"$APP" --screenshot "$OUT/now" --db "$WORK/data/library.sqlite" --peaks "$WORK/data/peaks.sqlite" \
       --select Amen_Break --query "jungle bass & breaks around 170" --layouts
"$APP" --without-groups-area --screenshot "$OUT" --db "$WORK/data/library.sqlite" --peaks "$WORK/data/peaks.sqlite" \
       --select Amen_Break --query "jungle bass & breaks around 170" --layouts
