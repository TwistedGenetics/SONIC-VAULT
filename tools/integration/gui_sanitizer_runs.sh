#!/bin/bash
# E-13 record for the integrated app (docs/parallel/integration/GUI-2026-12-14.md section 2): the app's
# self-tests and screenshot modes run under an ASan/UBSan or ThreadSanitizer build, each on its own scratch
# showcase library, with every sanitizer report written to a log file per run, then sorted into ours and
# third-party (classify_sanitizer_reports.py).
# usage: gui_sanitizer_runs.sh asan|tsan BUILD_DIR OUT_DIR [run ...]   (Linux; needs xvfb-run)
#   runs: editor-selftest evidence-selftest integration-selftest selection-selftest midi-selftest similarity-selftest
#         export-selftest groups-selftest lists-selftest pack-drop-selftest save-add-selftest break-selftest selection-batch organisation-screenshots screenshots (default: all)
set -u
SAN=$1; B=$(cd "$2" && pwd); R=$3; shift 3
KIND=gui-$SAN
ONLY="${*:-editor-selftest evidence-selftest integration-selftest selection-selftest midi-selftest similarity-selftest export-selftest groups-selftest lists-selftest pack-drop-selftest save-add-selftest break-selftest selection-batch organisation-screenshots screenshots}"
W=$(cd "$(dirname "$0")/../.." && pwd)
SV=$B/tools/svault/svault
APP=$(find "$B/app" -type f -name SonicVault -perm -u+x | head -1)
mkdir -p "$R"; [ $# -eq 0 ] && { rm -rf "$R"; mkdir -p "$R"; }
case $KIND in
  gui-asan) export ASAN_OPTIONS="detect_leaks=1:log_path=$R/LOG/asan" UBSAN_OPTIONS="print_stacktrace=1:log_path=$R/LOG/ubsan" ;;
  gui-tsan) export TSAN_OPTIONS="halt_on_error=0:second_deadlock_stack=1:history_size=4:log_path=$R/LOG/tsan" ;;
esac
showcase () {   # a fresh showcase library in $1 (svault without the sanitizer options)
  ( unset ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS
    "$SV" gen-showcase "$1/Samples" && "$SV" --db "$1/data/library.sqlite" add-library "$1/Samples" --name "Samples SSD" \
    && "$SV" --db "$1/data/library.sqlite" scan --threads 2 && "$SV" --db "$1/data/library.sqlite" seed-showcase ) > "$1/svault.log" 2>&1
}
run () {        # name, then the app's arguments; logs in $R/name
  local name=$1; shift
  case " $ONLY " in *" $name "*) ;; *) return ;; esac
  local D=$R/$name; rm -rf "$D"; mkdir -p "$D/LOG"
  local opts; opts=$(env | grep -E '^(ASAN|UBSAN|TSAN)_OPTIONS=' | sed "s#$R/LOG#$D/LOG#g")
  local start=$(date +%s)
  env $opts xvfb-run -a -s "-screen 0 1920x1200x24" "$APP" "$@" ${SV_APP_ARGS:-} > "$D/out.txt" 2>&1   # SV_APP_ARGS: for all of them, such as --groups-area (D-61)
  echo "$name: exit $? in $(( $(date +%s) - start )) s" | tee -a "$R/summary.txt"
}
for t in editor evidence integration selection midi similarity export groups lists pack-drop save-add; do
  case " $ONLY " in *" $t-selftest "*) rm -rf "$R/lib-$t"; mkdir -p "$R/lib-$t/data"; showcase "$R/lib-$t" ;; esac
done
run editor-selftest --editor-selftest "$R/editor-selftest/shots" --db "$R/lib-editor/data/library.sqlite" --peaks "$R/lib-editor/data/peaks.sqlite" --select Amen_Break
run evidence-selftest --evidence-selftest "$R/evidence-selftest/report" --db "$R/lib-evidence/data/library.sqlite" --peaks "$R/lib-evidence/data/peaks.sqlite"
run integration-selftest --integration-selftest "$R/integration-selftest/shots" --db "$R/lib-integration/data/library.sqlite" --peaks "$R/lib-integration/data/peaks.sqlite"
for t in selection similarity export groups lists pack-drop save-add; do
  run $t-selftest --$t-selftest "$R/$t-selftest/shots" --db "$R/lib-$t/data/library.sqlite" --peaks "$R/lib-$t/data/peaks.sqlite"
done
run midi-selftest --midi-selftest --db "$R/lib-midi/data/library.sqlite" --peaks "$R/lib-midi/data/peaks.sqlite"   # no virtual port on Linux
run break-selftest --break-selftest "$R/break-selftest/shots"   # D-74: makes a library of its own
# the selection self-test again with 3,000 more samples, all of them edited and undone at once (db::Batch)
case " $ONLY " in *" selection-batch "*)
  L=$R/lib-batch; rm -rf "$L"; mkdir -p "$L/data"; showcase "$L"
  # real files (copies of the shortest sample), so that the checks that play, open and export a sample apply to them too
  ( unset ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS
    HAT=$(find "$L/Samples" -name 'Hat_Closed_Dusty_02.wav' | head -1); mkdir -p "$L/Samples/Many"
    for i in $(seq 1 3000); do cp "$HAT" "$L/Samples/Many/Many_$(printf %04d "$i").wav"; done
    "$SV" --db "$L/data/library.sqlite" scan --threads 2 ) >> "$L/svault.log" 2>&1 ;; esac
run selection-batch --selection-selftest "$R/selection-batch/shots" --measure-batch --db "$R/lib-batch/data/library.sqlite" --peaks "$R/lib-batch/data/peaks.sqlite"
# B's organisation screenshots on a scratch copy (the breaks of screen 01 copied as B's script does; no 214k synthetic rows)
O=$R/lib-org; rm -rf "$O"; mkdir -p "$O/data"
( unset ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS
  "$SV" gen-showcase "$O/Samples"; AMEN=$(find "$O/Samples" -name 'Amen_Break_Chopped_170.wav' | head -1); DIR=$(dirname "$AMEN")
  for n in Break_Rolling_Cut_172 Break_Ghost_Snare_174 Break_Dusty_Shuffle_168 Break_Tight_Ride_170; do cp "$AMEN" "$DIR/$n.wav"; done
  "$SV" --db "$O/data/library.sqlite" add-library "$O/Samples" --name "Samples SSD"; "$SV" --db "$O/data/library.sqlite" scan --threads 2
  "$SV" --db "$O/data/library.sqlite" gen-rows --count 2000 --seed 1 ) > "$O/svault.log" 2>&1   # seedShowcaseOrganisation needs 148 more samples
run organisation-screenshots --screenshot "$R/organisation-screenshots/shots" --organisation --db "$O/data/library.sqlite" --peaks "$O/data/peaks.sqlite" \
    --icons "$O/data/icons" --seed-organisation --user-icons "$W/design/organisation/src/assets"
# the Phase 1 screenshots script's app run (make_screenshots.sh: the main window in every browser view)
S=$R/lib-shots; case " $ONLY " in *" screenshots "*) rm -rf "$S"; mkdir -p "$S/data"; showcase "$S" ;; esac
run screenshots --screenshot "$R/screenshots/shots" --db "$S/data/library.sqlite" --peaks "$S/data/peaks.sqlite" --select Amen_Break \
    --query "jungle bass & breaks around 170" --layouts
python3 -I "$W/tools/integration/classify_sanitizer_reports.py" "$W" "$R" | tee "$R/classified.txt"
