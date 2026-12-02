#!/bin/sh
# Rebuilds the upgrade fixtures for every released test-build schema (round 6, SV-R22):
#   library-d57332e-schema3.sqlite  (round 3/4 test build d57332e, schema 3)
#   library-aa4cf52-schema4.sqlite  (round 4 test build aa4cf52, schema 4)
#   library-c7b7b5f-schema5.sqlite  (Phase 1 acceptance build c7b7b5f7, schema 5; also receives
#                                    fixture_user_data_schema5.sql: cleared fields, acknowledgement
#                                    history and a content type set by you)
#   library-8a1adc4-schema6.sqlite  (round 7/8 build 8a1adc45b0ef, schema 6; starts from the schema 5
#                                    fixture so it carries that user data, then receives
#                                    fixture_user_data_schema6.sql: the SV-R38 volume state)
#   library-532f7f9-schema7.sqlite  (schema 7, the owner's library at the Phase 1 closeout (862e9c3d77d9);
#                                    written by 532f7f9, whose schema scripts and sv_db are byte-identical
#                                    to 862e9c3d77d9's; starts from the schema 6 fixture so it carries all
#                                    the earlier user data, records the folder walk, then receives
#                                    fixture_user_data_schema7.sql: a file found through a Finder alias
#                                    with user data on it, the SV-R44 state)
# Each of the first three starts from the first build's fixture (library-85407a4.sqlite, schema 2, made by
# make_legacy_fixture.sh), receives fixture_user_data.sql, and is then opened, migrated and fully
# scanned by that build's own svault, as the owner's library was.
# usage: make_schema_fixtures.sh SVAULT_d57332e SVAULT_aa4cf52 OUTPUT_DIR [SVAULT_c7b7b5f [SVAULT_8a1adc4 [SVAULT_532f7f9]]]
#   (pass "-" for a build to skip its fixture)
#   git worktree add /tmp/sv-d573 d57332e && cmake -S /tmp/sv-d573 -B /tmp/sv-d573/build -DSV_BUILD_APP=OFF ... --target svault
#   (the same for aa4cf52)
# The library folder is the one make_legacy_fixture.sh generates at /tmp/sv-legacy-fixture-library.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
[ -d /tmp/sv-legacy-fixture-library ] || { echo "run make_legacy_fixture.sh first"; exit 1; }
make_one() {
    SVAULT="$1"; OUT="$2"; EXTRA="$3"; START="${4:-}"
    WORK="$(mktemp -d)"
    if [ -n "$START" ]; then
        cp "$START" "$WORK/library.sqlite"
    else
        cp "$HERE/../../tests/fixtures/legacy/library-85407a4.sqlite" "$WORK/library.sqlite"
        python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); d.executescript(open(sys.argv[2]).read()); d.commit(); d.close()" "$WORK/library.sqlite" "$HERE/fixture_user_data.sql"
    fi
    "$SVAULT" --db "$WORK/library.sqlite" libraries
    "$SVAULT" --db "$WORK/library.sqlite" scan --threads 2
    [ -z "$EXTRA" ] || python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); d.executescript(open(sys.argv[2]).read()); d.commit(); d.close()" "$WORK/library.sqlite" "$EXTRA"
    python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); d.execute('PRAGMA wal_checkpoint(TRUNCATE)'); d.execute('VACUUM'); d.close()" "$WORK/library.sqlite"
    cp "$WORK/library.sqlite" "$OUT"
    rm -rf "$WORK"
}
[ "$1" = "-" ] || make_one "$1" "$3/library-d57332e-schema3.sqlite"
[ "$2" = "-" ] || make_one "$2" "$3/library-aa4cf52-schema4.sqlite"
[ -z "$4" ] || [ "$4" = "-" ] || make_one "$4" "$3/library-c7b7b5f-schema5.sqlite" "$HERE/fixture_user_data_schema5.sql"
[ -z "${5:-}" ] || [ "$5" = "-" ] || make_one "$5" "$3/library-8a1adc4-schema6.sqlite" "$HERE/fixture_user_data_schema6.sql" "$3/library-c7b7b5f-schema5.sqlite"
[ -z "${6:-}" ] || make_one "$6" "$3/library-532f7f9-schema7.sqlite" "$HERE/fixture_user_data_schema7.sql" "$3/library-8a1adc4-schema6.sqlite"
