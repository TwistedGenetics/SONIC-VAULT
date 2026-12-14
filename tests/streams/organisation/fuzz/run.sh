#!/bin/bash
# Coverage-guided fuzzing of Stream B's PNG, organisation-backup (C7) and portable-collection (.svcollection,
# doc 15) readers. Builds each harness, runs it for a bounded time, keeps the corpus, and measures line
# coverage of the kept corpus with gcov.
#
# Engines (ENGINE=...):
#   libfuzzer  clang -fsanitize=fuzzer,address,undefined (needs compiler-rt; Ubuntu: libclang-rt-18-dev).
#   driver     the in-house driver (driver.cpp) with GCC -fsanitize-coverage=trace-pc and ASan/UBSan, for
#              machines without a libFuzzer runtime.
#   auto       (default) libfuzzer when clang can link -fsanitize=fuzzer, otherwise driver.
# The CMake option SV_ORG_LIBFUZZER builds the same harnesses with libFuzzer.
#
# Usage, from the worktree and through the build lock (one compile at a time):
#   run.sh SECONDS SEED [WORKDIR]
# Libraries come from existing builds of the worktree (only the code under test is recompiled here):
#   LIBS=build/local-gui (or any build with sv_tests_organisation; plain, for libfuzzer and the gcov replay)
#   LIBS_ASAN=build/local-asan (SV_SANITIZE=ON; needed by the driver engine only)
set -euo pipefail
SECONDS_EACH=${1:?seconds per harness}
SEED=${2:?seed}
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
WORK=${3:-$(mktemp -d /tmp/sv-org-fuzz.XXXXXX)}
HERE=$ROOT/tests/streams/organisation/fuzz
CORPUS=$HERE/corpus          # the working corpus fuzzing grows: local, gitignored
SEEDS=$HERE/seeds            # committed: minimised from the corpus after each libFuzzer run
REGRESSIONS=$HERE/regressions   # committed: named inputs that once failed (replayed by ctest)
LIBS=${LIBS:-$ROOT/build/local}
LIBS_ASAN=${LIBS_ASAN:-$ROOT/build/asan}
case "$LIBS" in /*) ;; *) LIBS=$ROOT/$LIBS ;; esac
case "$LIBS_ASAN" in /*) ;; *) LIBS_ASAN=$ROOT/$LIBS_ASAN ;; esac
ENGINE=${ENGINE:-auto}
if [ "$ENGINE" = auto ]; then
  if echo 'extern "C" int LLVMFuzzerTestOneInput(const unsigned char*, unsigned long){return 0;}' > "$WORK/probe.cpp" 2>/dev/null \
     && clang++ -fsanitize=fuzzer "$WORK/probe.cpp" -o "$WORK/probe" 2>/dev/null; then ENGINE=libfuzzer; else ENGINE=driver; fi
fi
mkdir -p "$WORK" "$CORPUS/png" "$CORPUS/backup" "$CORPUS/collection" "$SEEDS" "$REGRESSIONS"
INC=(-I"$ROOT/tools/svault" -I"$ROOT/modules/sv_virtual/src")
for m in sv_virtual sv_core sv_contracts sv_db sv_search sv_library sv_audio_io sv_analysis sv_platform; do INC+=(-I"$ROOT/modules/$m/include"); done
DEF=(-DSV_SOURCE_DIR="\"$ROOT\"")
# SQLite as that build links it: the pinned amalgamation's archive, or the system library (SV_USE_SYSTEM_SQLITE).
sqlite() { local b=$1; if [ -f "$b/third_party/libsv_tp_sqlite.a" ]; then echo "$b/third_party/libsv_tp_sqlite.a"; else sed -n 's/^SQLite3_LIBRARY:FILEPATH=//p' "$b/CMakeCache.txt"; fi; }
libs() { local b=$1; echo "$b/modules/libsv_virtual.a $b/modules/libsv_search.a $b/modules/libsv_library.a $b/modules/libsv_db.a $b/modules/libsv_core.a $b/tools/svault/libsv_synthetic.a $b/modules/libsv_library.a $b/modules/libsv_audio_io.a $b/third_party/libsv_tp_decoders.a $b/modules/libsv_analysis.a $b/third_party/libsv_tp_ebur128.a $b/modules/libsv_platform.a $b/modules/libsv_db.a $b/modules/libsv_core.a $(sqlite "$b")"; }
SAN=(-fsanitize=address,undefined -fno-omit-frame-pointer)
COV=(-fsanitize-coverage=trace-pc)
O=$ROOT/modules/sv_virtual/src
PNG_SRC=("$O/Png.cpp")
BACKUP_SRC=("$O/Png.cpp" "$O/Backup.cpp" "$O/Internal.cpp" "$O/Icons.cpp" "$O/ChangeSet.cpp" "$ROOT/modules/sv_search/src/SmartQuery.cpp")
COLLECTION_SRC=("${BACKUP_SRC[@]}" "$O/Collection.cpp" "$O/Zip.cpp")

build() # name harness sources...
{
    local name=$1 harness=$2; shift 2
    local objs=()
    if [ "$ENGINE" = libfuzzer ]; then
        for s in "$@" "$HERE/$harness"; do
            local o="$WORK/$name-$(basename "$s" .cpp).o"
            clang++ -std=c++20 -O1 -g -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer "${INC[@]}" "${DEF[@]}" -c "$s" -o "$o"
            objs+=("$o")
        done
        clang++ -fsanitize=fuzzer,address,undefined -o "$WORK/fuzz-$name" "${objs[@]}" $(libs "$LIBS") -lpthread -ldl
    else
        for s in "$@" "$HERE/$harness"; do
            local o="$WORK/$name-$(basename "$s" .cpp).o"
            g++ -std=c++20 -O1 -g "${SAN[@]}" "${COV[@]}" "${INC[@]}" "${DEF[@]}" -c "$s" -o "$o"
            objs+=("$o")
        done
        g++ -std=c++20 -O1 -g "${SAN[@]}" "${INC[@]}" -c "$HERE/driver.cpp" -o "$WORK/$name-driver.o"
        g++ "${SAN[@]}" -o "$WORK/fuzz-$name" "${objs[@]}" "$WORK/$name-driver.o" $(libs "$LIBS_ASAN") -lpthread -ldl
    fi
    # Replay with gcov line counts (no sanitizers, no instrumentation for fuzzing).
    local robjs=()
    for s in "$@" "$HERE/$harness"; do
        local o="$WORK/cov-$name-$(basename "$s" .cpp).o"
        g++ -std=c++20 -O0 -g --coverage "${INC[@]}" "${DEF[@]}" -c "$s" -o "$o"
        robjs+=("$o")
    done
    g++ -std=c++20 -O0 -c "$HERE/replay.cpp" -o "$WORK/$name-replay.o"
    g++ --coverage -o "$WORK/replay-$name" "${robjs[@]}" "$WORK/$name-replay.o" $(libs "$LIBS") -lpthread -ldl
}

# fuzz NAME OUTDIR SEEDDIR...: OUTDIR is the kept corpus (new inputs are added to it).
fuzz()
{
    local name=$1 out=$2; shift 2
    echo "== $name: $SECONDS_EACH s, seed $SEED, engine $ENGINE"
    if [ "$ENGINE" = libfuzzer ]; then
        # New inputs go to a scratch corpus; afterwards only those that add coverage are merged into the kept
        # corpus (-merge=1), so it stays small. Crashes are written to WORK as crash-<sha1>.
        mkdir -p "$WORK/corpus-$name"
        "$WORK/fuzz-$name" -max_total_time="$SECONDS_EACH" -seed="$SEED" -max_len=262144 -rss_limit_mb=1536 -timeout=25 \
            -print_final_stats=1 -artifact_prefix="$WORK/" "$WORK/corpus-$name" "$out" "$@"
        echo "== $name: merging inputs that add coverage into $out (local, not committed)"
        "$WORK/fuzz-$name" -merge=1 -rss_limit_mb=1536 -timeout=25 -artifact_prefix="$WORK/" "$out" "$WORK/corpus-$name" 2>&1 | grep -E "MERGE-OUTER|ERROR|crash" || true
        # The committed seeds: the smallest set of inputs covering every edge the corpus reaches
        # (-set_cover_merge, edges only), replacing seeds/NAME. SEEDS_UPDATE=0 keeps them.
        if [ "${SEEDS_UPDATE:-1}" = 1 ]; then
            rm -rf "$SEEDS/$name.new"; mkdir -p "$SEEDS/$name.new"
            "$WORK/fuzz-$name" -set_cover_merge=1 -use_counters=0 -use_value_profile=0 -rss_limit_mb=1536 -timeout=25 -artifact_prefix="$WORK/" \
                "$SEEDS/$name.new" "$out" "$SEEDS/$name" 2>&1 | grep -E "MERGE-OUTER|ERROR" || true
            # Kept to a few dozen small files (lead, 14 December 2026): the SEEDS_MAX smallest of that set. The
            # harnesses write full-size seeds of their own at run time (SvFuzzWriteSeeds) and the PNG fixtures
            # stay in the repository, so the committed seeds are a head start and a regression replay, not
            # the whole corpus.
            ls -S -r "$SEEDS/$name.new" | tail -n +$(( ${SEEDS_MAX:-40} + 1 )) | while read -r f; do rm -f "$SEEDS/$name.new/$f"; done
            rm -rf "$SEEDS/$name"; mv "$SEEDS/$name.new" "$SEEDS/$name"
            echo "== $name: seeds kept: $(ls "$SEEDS/$name" | wc -l) files, $(du -sk "$SEEDS/$name" | cut -f1) KiB"
        fi
    else
        "$WORK/fuzz-$name" "$SECONDS_EACH" "$SEED" "$out" "$out" "$@"
    fi
}

echo "== build (engine $ENGINE; $( [ "$ENGINE" = libfuzzer ] && clang++ --version | head -1 || g++ --version | head -1 ))"
build png harness_png.cpp "${PNG_SRC[@]}"
build backup harness_backup.cpp "${BACKUP_SRC[@]}"
build collection harness_collection.cpp "${COLLECTION_SRC[@]}"

export ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=0
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
SEEDS_BACKUP=$WORK/seeds-backup
SEEDS_COLLECTION=$WORK/seeds-collection
mkdir -p "$SEEDS_BACKUP" "$SEEDS_COLLECTION"
# The seeds come from each harness's own organisation (SvFuzzWriteSeeds): through the gcov replay build,
# which runs the same code without the fuzzing engine.
"$WORK/replay-backup" --write-seeds "$SEEDS_BACKUP"
"$WORK/replay-collection" --write-seeds "$SEEDS_COLLECTION"
rm -f "$WORK"/*.gcda          # the coverage below is the corpus's alone, not the seed writing's
mkdir -p "$SEEDS/png" "$SEEDS/backup" "$SEEDS/collection"
fuzz png "$CORPUS/png" "$SEEDS/png" "$ROOT/tests/streams/organisation/fixtures/png" "$ROOT/tests/streams/organisation/fixtures/png-trns"
fuzz backup "$CORPUS/backup" "$SEEDS/backup" "$SEEDS_BACKUP"
fuzz collection "$CORPUS/collection" "$SEEDS/collection" "$SEEDS_COLLECTION"

echo "== coverage of the kept corpus (gcov, lines executed)"
( cd "$WORK" && "$WORK/replay-png" "$CORPUS/png" "$ROOT/tests/streams/organisation/fixtures/png" "$ROOT/tests/streams/organisation/fixtures/png-trns" \
  && gcov -n -o "$WORK" "$WORK/cov-png-Png.gcda" 2>/dev/null | grep -A1 "File '.*sv_virtual/src/Png.cpp'" )
( cd "$WORK" && "$WORK/replay-backup" "$CORPUS/backup" "$SEEDS_BACKUP" \
  && for f in Backup Internal Icons ChangeSet Png SmartQuery; do gcov -n -o "$WORK" "$WORK/cov-backup-$f.gcda" 2>/dev/null | grep -A1 "File '.*/$f.cpp'"; done )
( cd "$WORK" && "$WORK/replay-collection" "$CORPUS/collection" "$SEEDS_COLLECTION" \
  && for f in Collection Zip Internal Icons Png; do gcov -n -o "$WORK" "$WORK/cov-collection-$f.gcda" 2>/dev/null | grep -A1 "File '.*/$f.cpp'"; done )
echo "== working corpus (local): $(ls "$CORPUS/png" | wc -l) png, $(ls "$CORPUS/backup" | wc -l) backup, $(ls "$CORPUS/collection" | wc -l) collection inputs in $CORPUS"
echo "== committed seeds: $(ls "$SEEDS/png" | wc -l) png, $(ls "$SEEDS/backup" | wc -l) backup, $(ls "$SEEDS/collection" | wc -l) collection; regressions: $(find "$REGRESSIONS" -type f | wc -l)"
