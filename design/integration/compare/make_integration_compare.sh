#!/bin/bash
# Integration (D-48; docs/parallel/INTEGRATION-TESTS.md, row "Organisation and editor GUI"): the integrated app
# renders Stream B's organisation screens and Stream C's variant A editor opened from it, on synthetic showcase
# data, for comparison with the approved mockups. Not baselines (tests/gui/baselines is not touched).
# Usage (Linux, from the worktree):
#   xvfb-run -a -s "-screen 0 1920x1200x24" design/integration/compare/make_integration_compare.sh BUILD_DIR WORKDIR
# Exit status: 0 when the app's runs and the composition succeeded (the self-tests' own results are printed).
set -uo pipefail
BUILD=${1:?build folder with SonicVaultApp and svault}
WORK=${2:?scratch folder}
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
HERE=$ROOT/design/integration/compare
SVAULT=$BUILD/tools/svault/svault
APP=$(find "$BUILD/app" -type f -name SonicVault -perm -u+x | head -1)
rm -rf "$WORK"; mkdir -p "$WORK"
status=0

# 1. Stream B's organisation screens, made as design/organisation/compare/make_compare.sh makes them, except that
#    the organisation schema is the integrated migration 9 (built in), not the proposal applied by hand.
O=$WORK/org; mkdir -p "$O/data" "$O/out"
"$SVAULT" gen-showcase "$O/Samples" > "$O/svault.log" 2>&1
AMEN=$(find "$O/Samples" -name 'Amen_Break_Chopped_170.wav' | head -1)
DIR=$(dirname "$AMEN")
for n in Break_Rolling_Cut_172 Break_Ghost_Snare_174 Break_Dusty_Shuffle_168; do cp "$AMEN" "$DIR/$n.wav"; done
mkdir -p "$O/Archive"; cp "$AMEN" "$O/Archive/Break_Tight_Ride_170.wav"
{
  "$SVAULT" --db "$O/data/library.sqlite" add-library "$O/Samples" --name "Samples SSD"
  "$SVAULT" --db "$O/data/library.sqlite" add-library "$O/Archive" --name "Archive HDD"
  "$SVAULT" --db "$O/data/library.sqlite" scan --threads 2
} >> "$O/svault.log" 2>&1
mv "$O/Archive" "$O/Archive.offline"
HAVE=$(python3 -I -c "import sqlite3,sys; print(sqlite3.connect(sys.argv[1]).execute('SELECT count(*) FROM sample_files').fetchone()[0])" "$O/data/library.sqlite")
"$SVAULT" --db "$O/data/library.sqlite" gen-rows --count $((214388 - HAVE)) --seed 1 >> "$O/svault.log" 2>&1
"$APP" --screenshot "$O/out" --organisation --db "$O/data/library.sqlite" --peaks "$O/data/peaks.sqlite" \
       --icons "$O/data/icons" --seed-organisation --user-icons "$ROOT/design/organisation/src/assets" > "$O/app.log" 2>&1
rc=$?; echo "organisation screenshots: rc=$rc"; [ $rc -eq 0 ] || status=1

# 2. The editor opened from the app: --editor-selftest (E-6) and --integration-selftest (the editor on a sample in
#    a B collection and smart folder; undo per window), each on a fresh showcase library.
for t in editor integration; do
  E=$WORK/$t; mkdir -p "$E/data" "$E/out"
  {
    "$SVAULT" gen-showcase "$E/Samples"
    "$SVAULT" --db "$E/data/library.sqlite" add-library "$E/Samples" --name "Samples SSD"
    "$SVAULT" --db "$E/data/library.sqlite" scan --threads 2
    "$SVAULT" --db "$E/data/library.sqlite" seed-showcase
  } > "$E/svault.log" 2>&1
  extra=(); [ $t = editor ] && extra=(--select Amen_Break)
  "$APP" --$t-selftest "$E/out" --db "$E/data/library.sqlite" --peaks "$E/data/peaks.sqlite" "${extra[@]}" > "$E/selftest.txt" 2>&1
  rc=$?; echo "--$t-selftest: rc=$rc"; cat "$E/selftest.txt"; [ $rc -eq 0 ] || status=1
done

# 3. Composition against the approved mockups (variant A from its approval commit 7bb705f; B's from design/organisation/png)
git -C "$ROOT" show 7bb705f:design/editor/variant-a-studio.png > "$WORK/variant-a-studio.png"
python3 -I "$HERE/compose_integration.py" "$ROOT" "$WORK" "$HERE" || status=1
exit $status
