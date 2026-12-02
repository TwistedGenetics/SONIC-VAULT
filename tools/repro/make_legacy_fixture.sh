#!/bin/sh
# Rebuilds tests/fixtures/legacy/library-85407a4.sqlite with the first test build's own code.
# usage: make_legacy_fixture.sh WORKTREE_AT_85407a4 ITS_BUILD_DIR OUTPUT.sqlite
#   git worktree add /tmp/old 85407a4 && cmake -S /tmp/old -B /tmp/old/build -DSV_BUILD_APP=OFF ... && cmake --build /tmp/old/build --target svault
set -e
OLD="$1"; BUILD="$2"; OUT="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
INCS=""
for d in "$OLD"/modules/*/include; do INCS="$INCS -I$d"; done
c++ -std=c++20 -O1 $INCS "$HERE/legacy_fixture_85407a4.cpp" -o "$WORK/legacy_fixture" \
    "$BUILD/modules/libsv_library.a" "$BUILD/modules/libsv_analysis.a" "$BUILD/modules/libsv_audio_io.a" "$BUILD/modules/libsv_platform.a" \
    "$BUILD/modules/libsv_db.a" "$BUILD/modules/libsv_core.a" "$BUILD/third_party/libsv_tp_ebur128.a" "$BUILD/third_party/libsv_tp_decoders.a" \
    -lsqlite3 -lpthread
rm -f "$OUT"
# The library folder is a fixed path so the fixture is reproducible; the test re-points it.
rm -rf /tmp/sv-legacy-fixture-library
"$WORK/legacy_fixture" /tmp/sv-legacy-fixture-library "$OUT" "$HERE/../../tests/fixtures/encoded"
rm -f "$OUT-wal" "$OUT-shm"
rm -rf "$WORK"
