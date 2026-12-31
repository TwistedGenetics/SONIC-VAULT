#!/bin/sh
# SV-ENG-053 (ADR-0045; Review 13, ruling 1): Repitch in front of Classic Akai Revised, as the PACKAGED app renders it on this machine.
#   check_akai_chain.sh APP DATA RESULTS [SECOND]
#     APP      the .dmg, or the program itself
#     DATA     tests/streams/editor/data (the two sounds and akai_chain_linux.json)
#     RESULTS  a folder for the output, kept as evidence
#     SECOND   sv_akai_app_link of the same build: only read when a value differs, to say which kind of difference it is
# Expected: 72 lines that end in "| EQUAL to Linux", then "akai chain in this program: 72 of 72 equal to the recording made on Linux", exit code 0;
# on arm64 also no fused instruction in any r8brain function of the app.
# Everything else fails this step, a missing answer included. How a difference is judged (fixed on 31 December 2026, before any Mac run):
#   FUSED     an r8brain function holds fused instructions: the repair is not in this program. SV-ENG-053 stays, the candidate is held.
#   UNEQUAL   SECOND, linked by the same rule in the same build, gives other values than the app: the cause of SV-ENG-053 is still there. Held.
#   SYSTEM    both give the same values, others than Linux: this system's sin, cos and exp are the likely reason. Not a pass: the values, and
#             whether joins moved ("moved by" lines), go to the reviewer. The recording is not replaced.
# A pass speaks for these 24 sounds on this machine. It does not close SV-ENG-053: real sounds, old projects and the owner's ears come after it.
set -u
[ $# -ge 3 ] || { sed -n '2,8p' "$0"; exit 2; }
APP=$1; DATA=$2; OUT=$3; SECOND=${4:-}
mkdir -p "$OUT" || exit 2
bad=0
fail() { echo "FAIL: $*" | tee -a "$OUT/verdict.txt"; bad=1; }
: > "$OUT/verdict.txt"

MNT=
cleanup() { [ -z "$MNT" ] || hdiutil detach "$MNT" > /dev/null 2>&1 || hdiutil detach -force "$MNT" > /dev/null 2>&1; }
trap cleanup EXIT
case "$APP" in
  *.dmg)
    MNT=$(mktemp -d); n=0
    until hdiutil attach -nobrowse -readonly -mountpoint "$MNT" "$APP" > /dev/null; do n=$((n + 1)); [ "$n" -ge 5 ] && { MNT=; fail "cannot mount $APP"; exit 1; }; sleep 5; done
    APP="$MNT/SonicVault.app/Contents/MacOS/SonicVault" ;;
esac
[ -x "$APP" ] || { fail "no program at $APP"; exit 1; }
for f in akai_chain_linux.json akai_near_tie_100.f32 akai_near_tie_45.f32; do [ -s "$DATA/$f" ] || { fail "$DATA/$f is missing"; exit 1; }; done

# What it runs on. A Mac with an Intel processor, or the Intel half of a program under Rosetta, says nothing about SV-ENG-053.
{ uname -sm; [ "$(uname -s)" != Darwin ] || { sysctl -n machdep.cpu.brand_string; sw_vers; }; "$APP" --build-info 2>&1; } > "$OUT/machine.txt"
cat "$OUT/machine.txt"
if [ "$(uname -s)" = Darwin ]; then
  [ "$(uname -m)" = arm64 ] || fail "this Mac is not Apple Silicon ($(uname -m))"
  lipo -archs "$APP" | grep -qw arm64 || fail "the program holds no arm64 code"
  [ "$(sysctl -n sysctl.proc_translated 2> /dev/null || echo 0)" = 0 ] || fail "running under Rosetta"
  grep -qx 'process arm64, native' "$OUT/machine.txt" || fail "the app's own process does not say that it is native arm64"
fi

# The machine code: r8brain without fused arithmetic (GCC and Clang fuse by default on arm64; with the rule there are none).
case "$(uname -m)" in arm64|aarch64) DISASSEMBLE=${DISASSEMBLE:-yes} ;; *) DISASSEMBLE=${DISASSEMBLE:-no} ;; esac
if [ "$DISASSEMBLE" = yes ]; then
  only=; [ "$(uname -s)" != Darwin ] || only=--arch=arm64
  ${OBJDUMP:-objdump} -d $only "$APP" 2> "$OUT/objdump-errors.txt" | awk '
    /^[0-9a-f]+ <.*>:/ { r = ($0 ~ /3r8b|r8b::/); if (r) f++; name = $2 }
    r && /[ \t]f(n?m(add|sub)|ml[as])[ \t.]/ { n++; if (!(name in seen)) { seen[name] = 1; print "fused: " name } }
    END { print "r8brain functions: " f + 0 ", fused instructions in them: " n + 0 }' > "$OUT/fused.txt"
  tail -1 "$OUT/fused.txt"
  case "$(tail -1 "$OUT/fused.txt")" in
    "r8brain functions: 0,"*) fail "no r8brain function was found in the program (names stripped, or objdump failed): not checked is not a pass" ;;
    *"in them: 0") ;;
    *) fail "FUSED: r8brain is compiled with fused arithmetic in this program (names in fused.txt)" ;;
  esac
fi

"$APP" --akai-chain "$DATA" > "$OUT/app.txt" 2> "$OUT/app-errors.txt"; code=$?
cat "$OUT/app.txt" "$OUT/app-errors.txt"
values() { grep -E '(SHA-256|moved by): ' "$1" | sed -e 's/ | EQUAL to Linux$//' -e 's/ | DIFFERS from Linux: .*$//' -e 's/ | NO RECORDING$//'; }
lines=$(values "$OUT/app.txt" | wc -l | tr -d ' ')
equal=$(grep -c ' | EQUAL to Linux$' "$OUT/app.txt")
if [ "$lines" -ne 72 ]; then
  fail "the app gave $lines values, not 72 (exit code $code)"
elif [ "$equal" -ne 72 ]; then
  joins=$(grep -c 'moved by: .* | DIFFERS' "$OUT/app.txt")
  if [ -z "$SECOND" ] || [ ! -x "$SECOND" ]; then fail "$((72 - equal)) of 72 values differ from Linux, joins in $joins of 24 sounds; no second program to compare with"
  else
    "$SECOND" "$DATA" > "$OUT/second.txt" 2>&1
    values "$OUT/app.txt" > "$OUT/app-values.txt"; values "$OUT/second.txt" > "$OUT/second-values.txt"
    if cmp -s "$OUT/app-values.txt" "$OUT/second-values.txt"
    then fail "SYSTEM: $((72 - equal)) of 72 values differ from Linux, joins in $joins of 24 sounds; the second program of this build agrees with the app. For the reviewer"
    else fail "UNEQUAL: the app and the second program of this build differ from each other: SV-ENG-053 is still there"; diff "$OUT/app-values.txt" "$OUT/second-values.txt"; fi
  fi
elif [ "$code" -ne 0 ] || ! grep -qx 'akai chain in this program: 72 of 72 equal to the recording made on Linux' "$OUT/app.txt"; then
  fail "72 equal lines, but exit code $code or no closing line"
fi
[ "$bad" = 0 ] && echo "PASS: 72 of 72 values of the packaged app equal to the recording ($(uname -sm)). SV-ENG-053 stays open for real sounds, old projects and listening" | tee -a "$OUT/verdict.txt"
exit $bad
