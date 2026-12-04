#!/bin/bash
# Coverage-guided fuzzing of Stream B's PNG and organisation-backup readers in this sandbox, with the
# in-house driver (driver.cpp) because no libFuzzer runtime is installed here (clang ships no compiler-rt
# in this sandbox). In CI the same harnesses build with libFuzzer: -DSV_ORG_LIBFUZZER=ON with clang.
# Builds, runs each harness for a bounded time, keeps the corpus, and measures line coverage with gcov.
# Run from the worktree through the build lock:
#   tools/dev/locked-build.sh bash tests/streams/organisation/fuzz/run.sh SECONDS SEED [WORKDIR]
# Needs build/asan (SV_SANITIZE=ON) and build/local built (sv_tests_organisation), for their libraries.
set -euo pipefail
SECONDS_EACH=${1:?seconds per harness}
SEED=${2:?seed}
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
WORK=${3:-$(mktemp -d /tmp/sv-org-fuzz.XXXXXX)}
HERE=$ROOT/tests/streams/organisation/fuzz
CORPUS=$HERE/corpus
mkdir -p "$WORK" "$CORPUS/png" "$CORPUS/backup"
INC=(-I"$ROOT/tools/svault" -I"$ROOT/modules/sv_virtual/src")
for m in sv_virtual sv_core sv_contracts sv_db sv_search sv_library sv_audio_io sv_analysis sv_platform; do INC+=(-I"$ROOT/modules/$m/include"); done
DEF=(-DSV_SOURCE_DIR="\"$ROOT\"")
# SQLite as that build links it: the pinned amalgamation's archive, or the system library (SV_USE_SYSTEM_SQLITE).
sqlite() { local b=$1; if [ -f "$b/third_party/libsv_tp_sqlite.a" ]; then echo "$b/third_party/libsv_tp_sqlite.a"; else sed -n 's/^SQLite3_LIBRARY:FILEPATH=//p' "$b/CMakeCache.txt"; fi; }
libs() { local b=$1; echo "$b/modules/libsv_virtual.a $b/modules/libsv_search.a $b/modules/libsv_library.a $b/modules/libsv_db.a $b/modules/libsv_core.a $b/tools/svault/libsv_synthetic.a $b/modules/libsv_library.a $b/modules/libsv_audio_io.a $b/third_party/libsv_tp_decoders.a $b/modules/libsv_analysis.a $b/third_party/libsv_tp_ebur128.a $b/modules/libsv_platform.a $b/modules/libsv_db.a $b/modules/libsv_core.a $(sqlite "$b")"; }
SAN=(-fsanitize=address,undefined -fno-omit-frame-pointer)
COV=(-fsanitize-coverage=trace-pc)
PNG_SRC=("$ROOT/modules/sv_virtual/src/Png.cpp")
BACKUP_SRC=("$ROOT/modules/sv_virtual/src/Png.cpp" "$ROOT/modules/sv_virtual/src/Backup.cpp" "$ROOT/modules/sv_virtual/src/Internal.cpp"
            "$ROOT/modules/sv_virtual/src/Icons.cpp" "$ROOT/modules/sv_virtual/src/ChangeSet.cpp" "$ROOT/modules/sv_search/src/SmartQuery.cpp")

build() # name harness sources...
{
    local name=$1 harness=$2; shift 2
    local objs=()
    for s in "$@" "$HERE/$harness"; do
        local o="$WORK/$name-$(basename "$s" .cpp).o"
        g++ -std=c++20 -O1 -g "${SAN[@]}" "${COV[@]}" "${INC[@]}" "${DEF[@]}" -c "$s" -o "$o"
        objs+=("$o")
    done
    g++ -std=c++20 -O1 -g "${SAN[@]}" "${INC[@]}" -c "$HERE/driver.cpp" -o "$WORK/$name-driver.o"
    g++ "${SAN[@]}" -o "$WORK/fuzz-$name" "${objs[@]}" "$WORK/$name-driver.o" $(libs "$ROOT/build/asan") -lpthread -ldl
    # Replay with gcov line counts (no sanitizers, no trace-pc).
    local robjs=()
    for s in "$@" "$HERE/$harness"; do
        local o="$WORK/cov-$name-$(basename "$s" .cpp).o"
        g++ -std=c++20 -O0 -g --coverage "${INC[@]}" "${DEF[@]}" -c "$s" -o "$o"
        robjs+=("$o")
    done
    g++ -std=c++20 -O0 -c "$HERE/replay.cpp" -o "$WORK/$name-replay.o"
    g++ --coverage -o "$WORK/replay-$name" "${robjs[@]}" "$WORK/$name-replay.o" $(libs "$ROOT/build/local") -lpthread -ldl
}

echo "== build ($(g++ --version | head -1))"
build png harness_png.cpp "${PNG_SRC[@]}"
build backup harness_backup.cpp "${BACKUP_SRC[@]}"

export ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=0
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
SEEDS=$WORK/seeds-backup
"$WORK/fuzz-backup" --write-seeds "$SEEDS"
echo "== png: $SECONDS_EACH s, seed $SEED"
"$WORK/fuzz-png" "$SECONDS_EACH" "$SEED" "$CORPUS/png" "$CORPUS/png" "$ROOT/tests/streams/organisation/fixtures/png" "$ROOT/tests/streams/organisation/fixtures/png-trns"
echo "== backup: $SECONDS_EACH s, seed $SEED"
"$WORK/fuzz-backup" "$SECONDS_EACH" "$SEED" "$CORPUS/backup" "$CORPUS/backup" "$SEEDS"

echo "== coverage of the kept corpus (gcov, lines executed)"
( cd "$WORK" && "$WORK/replay-png" "$CORPUS/png" "$ROOT/tests/streams/organisation/fixtures/png" "$ROOT/tests/streams/organisation/fixtures/png-trns" \
  && gcov -n -o "$WORK" "$WORK/cov-png-Png.gcda" 2>/dev/null | grep -A1 "File '.*sv_virtual/src/Png.cpp'" )
( cd "$WORK" && "$WORK/replay-backup" "$CORPUS/backup" "$SEEDS" \
  && for f in Backup Internal Icons ChangeSet Png SmartQuery; do gcov -n -o "$WORK" "$WORK/cov-backup-$f.gcda" 2>/dev/null | grep -A1 "File '.*/$f.cpp'"; done )
echo "== corpus kept: $(ls "$CORPUS/png" | wc -l) png, $(ls "$CORPUS/backup" | wc -l) backup inputs in $CORPUS"
