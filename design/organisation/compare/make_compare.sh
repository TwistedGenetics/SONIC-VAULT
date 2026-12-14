#!/bin/bash
# Side-by-side comparison of the implemented organisation screens with the approved mockups (D-34).
# Builds the mockups' example content in a scratch folder, renders the implemented screens at 1600 x 1000
# (1x and 2x) and composes mockup | implementation images with a difference image. Not baselines.
# Usage (Linux, from the worktree):  xvfb-run -a design/organisation/compare/make_compare.sh BUILD_DIR WORKDIR
set -euo pipefail
BUILD=${1:?build folder with SonicVaultApp and svault}
WORK=${2:?scratch folder}
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
HERE=$ROOT/design/organisation/compare
SVAULT=$BUILD/tools/svault/svault
APP=$(find "$BUILD/app" -type f -name SonicVault -perm -u+x | head -1)
rm -rf "$WORK"; mkdir -p "$WORK/data" "$WORK/out"
# The showcase library, plus the breaks of screen 01 (copies of the generated Amen break under the mockup's
# names: the audio is the same, the names and tempos are the mockup's) and the Archive HDD library, which
# goes offline after it is scanned (screen 01's "Archive HDD offline").
"$SVAULT" gen-showcase "$WORK/Samples"
AMEN=$(find "$WORK/Samples" -name 'Amen_Break_Chopped_170.wav' | head -1)
DIR=$(dirname "$AMEN")
for n in Break_Rolling_Cut_172 Break_Ghost_Snare_174 Break_Dusty_Shuffle_168; do cp "$AMEN" "$DIR/$n.wav"; done
mkdir -p "$WORK/Archive"
cp "$AMEN" "$WORK/Archive/Break_Tight_Ride_170.wav"
"$SVAULT" --db "$WORK/data/library.sqlite" add-library "$WORK/Samples" --name "Samples SSD"
"$SVAULT" --db "$WORK/data/library.sqlite" add-library "$WORK/Archive" --name "Archive HDD"
"$SVAULT" --db "$WORK/data/library.sqlite" scan --threads 2
mv "$WORK/Archive" "$WORK/Archive.offline"
# The catalogue size the mockups show (All Samples 214,388): synthetic catalogue rows without audio.
HAVE=$(python3 -c "import sqlite3,sys; print(sqlite3.connect(sys.argv[1]).execute('SELECT count(*) FROM sample_files').fetchone()[0])" "$WORK/data/library.sqlite")
"$SVAULT" --db "$WORK/data/library.sqlite" gen-rows --count $((214388 - HAVE)) --seed 1
"$APP" --screenshot "$WORK/out" --organisation --db "$WORK/data/library.sqlite" --peaks "$WORK/data/peaks.sqlite" \
       --icons "$WORK/data/icons" --seed-organisation --user-icons "$ROOT/design/organisation/src/assets"
python3 -I "$HERE/compose.py" "$ROOT/design/organisation/png" "$WORK/out" "$HERE"
