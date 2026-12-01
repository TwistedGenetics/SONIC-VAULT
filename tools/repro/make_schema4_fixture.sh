#!/bin/sh
# Rebuilds tests/fixtures/legacy/library-aa4cf52-schema4.sqlite: the first test build's fixture
# (library-85407a4.sqlite) opened, migrated to schema 4 and fully scanned by the round 4 build's own
# code (commit aa4cf52), as the owner's library was at round 5. Round 5's upgrade test and the
# packaged-app check start from it.
# usage: make_schema4_fixture.sh SVAULT_BUILT_AT_aa4cf52 OUTPUT.sqlite
#   git worktree add /tmp/sv-aa4 aa4cf52
#   cmake -S /tmp/sv-aa4 -B /tmp/sv-aa4/build -G Ninja -DSV_BUILD_APP=OFF -DSV_BUILD_TESTS=OFF ... && cmake --build /tmp/sv-aa4/build --target svault
# The library folder is the one make_legacy_fixture.sh generates at /tmp/sv-legacy-fixture-library
# (run that first if it is missing); the tests regenerate the audio and re-point the library.
set -e
OLD_SVAULT="$1"; OUT="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d /tmp/sv-legacy-fixture-library ] || { echo "run make_legacy_fixture.sh first (it generates /tmp/sv-legacy-fixture-library)"; exit 1; }
WORK="$(mktemp -d)"
cp "$HERE/../../tests/fixtures/legacy/library-85407a4.sqlite" "$WORK/library.sqlite"
"$OLD_SVAULT" --db "$WORK/library.sqlite" libraries            # migrations 0003 and 0004, with a backup
"$OLD_SVAULT" --db "$WORK/library.sqlite" scan --threads 2      # the round 4 build's own analysis
python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); d.execute('PRAGMA wal_checkpoint(TRUNCATE)'); d.execute('VACUUM'); d.close()" "$WORK/library.sqlite"
cp "$WORK/library.sqlite" "$OUT"
rm -rf "$WORK"
