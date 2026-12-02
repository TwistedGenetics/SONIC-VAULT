#!/bin/sh
# Checks the application taken out of the final DMG, not the development build (round 4
# installation blocker). It must:
#   - be the commit being built and carry the latest schema version in schema/migrations;
#   - back up and upgrade an older library (the first test build's, schema 2), keeping user data;
#   - back up and upgrade schema 3 (d57332e) and schema 4 (aa4cf52, the owner's library at round 5)
#     libraries written by those builds, keeping user data and collections; likewise schemas 5, 6 and 7
#     (7: the owner's library at the Phase 1 closeout, with a file found through a Finder alias, SV-R44);
#   - open a library already at the current schema (the owner's case after an upgrade);
#   - refuse a library newer than itself and leave that file byte-for-byte unchanged.
# usage: check_packaged_app.sh DMG
set -eu
DMG="$1"
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=$(mktemp -d)
fail() { echo "FAIL: $*"; exit 1; }

MNT="$WORK/mnt"; mkdir -p "$MNT"
n=0; until hdiutil attach -nobrowse -readonly -mountpoint "$MNT" "$DMG"; do n=$((n + 1)); [ "$n" -ge 5 ] && fail "cannot mount $DMG"; sleep 5; done
[ -x "$MNT/SonicVault.app/Contents/MacOS/SonicVault" ] || fail "no SonicVault.app in the DMG"
cp -R "$MNT/SonicVault.app" "$WORK/"
hdiutil detach "$MNT" || hdiutil detach -force "$MNT"
APP="$WORK/SonicVault.app/Contents/MacOS/SonicVault"
codesign --verify --deep --strict "$WORK/SonicVault.app" || fail "packaged app signature does not verify"

# 1. Identity: the commit and schema compiled into the packaged executable.
INFO=$("$APP" --build-info) || fail "--build-info failed"
echo "$INFO"
EXPECT_COMMIT=$(git -C "$ROOT" rev-parse --short=12 HEAD)
EXPECT_SCHEMA=$(ls "$ROOT/schema/migrations" | sed -n 's/^\([0-9][0-9][0-9][0-9]\)_.*\.sql$/\1/p' | sort -n | tail -1 | sed 's/^0*//')
echo "$INFO" | grep -qx "commit $EXPECT_COMMIT" || fail "packaged app is not commit $EXPECT_COMMIT"
echo "$INFO" | grep -qx "schema $EXPECT_SCHEMA" || fail "packaged app is not schema $EXPECT_SCHEMA (latest migration file)"

count() { python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); print(d.execute(sys.argv[2]).fetchone()[0])" "$@"; }

# 2. An older library: backed up, upgraded, user data kept.
mkdir -p "$WORK/data"
DB="$WORK/data/library.sqlite"
cp "$ROOT/tests/fixtures/legacy/library-85407a4.sqlite" "$DB"
SAMPLES=$(count "$DB" "SELECT count(*) FROM sample_files")
OUT=$("$APP" --check-database "$DB") || fail "the packaged app refused a schema-2 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 2 -> $EXPECT_SCHEMA " || fail "schema-2 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading"
[ "$(count "$DB" "SELECT count(*) FROM sample_files")" = "$SAMPLES" ] || fail "sample count changed by the upgrade"
[ "$(count "$DB" "SELECT count(*) FROM sample_user WHERE notes = 'play out at 174' AND rating = 5")" = "1" ] || fail "user notes or rating lost"

# 2a. Schema 3, written and scanned by the round 3/4 test build (d57332e), with collections and favourites.
DB3="$WORK/data3/library.sqlite"; mkdir -p "$WORK/data3"
cp "$ROOT/tests/fixtures/legacy/library-d57332e-schema3.sqlite" "$DB3"
OUT=$("$APP" --check-database "$DB3") || fail "the packaged app refused a schema-3 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 3 -> $EXPECT_SCHEMA " || fail "schema-3 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data3/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading the schema-3 library"
[ "$(count "$DB3" "SELECT count(*) FROM collection_items")" = "3" ] || fail "collection items lost in the schema-3 upgrade"
[ "$(count "$DB3" "SELECT count(*) FROM sample_user WHERE favourite = 1")" = "2" ] || fail "favourites lost in the schema-3 upgrade"

# 2b. The owner's library at round 5: schema 4, written and scanned by the round 4 build.
DB4="$WORK/data4/library.sqlite"; mkdir -p "$WORK/data4"
cp "$ROOT/tests/fixtures/legacy/library-aa4cf52-schema4.sqlite" "$DB4"
SAMPLES4=$(count "$DB4" "SELECT count(*) FROM sample_files")
OUT=$("$APP" --check-database "$DB4") || fail "the packaged app refused a schema-4 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 4 -> $EXPECT_SCHEMA " || fail "schema-4 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data4/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading the schema-4 library"
[ "$(count "$DB4" "SELECT count(*) FROM sample_files")" = "$SAMPLES4" ] || fail "sample count changed by the schema-4 upgrade"
[ "$(count "$DB4" "SELECT count(*) FROM sample_attributes WHERE source = 'user_override' AND locked = 1")" = "1" ] || fail "locked user value lost in the schema-4 upgrade"
[ "$(count "$DB4" "SELECT count(*) FROM sample_user WHERE notes = 'play out at 174' AND rating = 5")" = "1" ] || fail "user notes or rating lost in the schema-4 upgrade"
[ "$(count "$DB4" "SELECT count(*) FROM collection_items")" = "3" ] || fail "collection items lost in the schema-4 upgrade"

# 2c. The owner's library at the final cycle: schema 5, written and scanned by the acceptance build
#     (c7b7b5f7), with a cleared category and root note, acknowledgement history and a type set by you.
DB5="$WORK/data5/library.sqlite"; mkdir -p "$WORK/data5"
cp "$ROOT/tests/fixtures/legacy/library-c7b7b5f-schema5.sqlite" "$DB5"
SAMPLES5=$(count "$DB5" "SELECT count(*) FROM sample_files")
OUT=$("$APP" --check-database "$DB5") || fail "the packaged app refused a schema-5 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 5 -> $EXPECT_SCHEMA " || fail "schema-5 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data5/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading the schema-5 library"
[ "$(count "$DB5" "SELECT count(*) FROM sample_files")" = "$SAMPLES5" ] || fail "sample count changed by the schema-5 upgrade"
[ "$(count "$DB5" "SELECT count(*) FROM warning_acknowledgements WHERE sample_id = 1")" = "2" ] || fail "acknowledgement history lost in the schema-5 upgrade"
[ "$(count "$DB5" "SELECT count(*) FROM sample_attributes WHERE value_state = 'not_applicable' AND source = 'user_override'")" = "2" ] || fail "cleared fields lost in the schema-5 upgrade"
[ "$(count "$DB5" "SELECT count(*) FROM sample_files WHERE content_type_user = 'loop'")" = "1" ] || fail "type set by you lost in the schema-5 upgrade"
[ "$(count "$DB5" "SELECT count(*) FROM collection_items")" = "3" ] || fail "collection items lost in the schema-5 upgrade"

# 2d. The owner's library at round 10: schema 6, written and scanned by build 8a1adc45b0ef (carries
#     the schema 5 user data; its volume row is in the SV-R38 'unknown' state).
DB6="$WORK/data6/library.sqlite"; mkdir -p "$WORK/data6"
cp "$ROOT/tests/fixtures/legacy/library-8a1adc4-schema6.sqlite" "$DB6"
SAMPLES6=$(count "$DB6" "SELECT count(*) FROM sample_files")
OUT=$("$APP" --check-database "$DB6") || fail "the packaged app refused a schema-6 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 6 -> $EXPECT_SCHEMA " || fail "schema-6 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data6/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading the schema-6 library"
[ "$(count "$DB6" "SELECT count(*) FROM sample_files")" = "$SAMPLES6" ] || fail "sample count changed by the schema-6 upgrade"
[ "$(count "$DB6" "SELECT count(*) FROM warning_acknowledgements WHERE sample_id = 1")" = "2" ] || fail "acknowledgement history lost in the schema-6 upgrade"
[ "$(count "$DB6" "SELECT count(*) FROM sample_attributes WHERE value_state = 'not_applicable' AND source = 'user_override'")" = "2" ] || fail "cleared fields lost in the schema-6 upgrade"
[ "$(count "$DB6" "SELECT count(*) FROM sample_files WHERE content_type_user = 'loop'")" = "1" ] || fail "type set by you lost in the schema-6 upgrade"
[ "$(count "$DB6" "SELECT count(*) FROM collection_items")" = "3" ] || fail "collection items lost in the schema-6 upgrade"
[ "$(count "$DB6" "SELECT count(*) FROM pragma_table_info('scan_jobs') WHERE name = 'discovery_json'")" = "1" ] || fail "folder-walk record column missing after the schema-6 upgrade"

# 2e. The owner's library at the Phase 1 closeout: schema 7 (its scripts are byte-identical to those of
#     862e9c3d77d9), written and scanned by 532f7f9 from the schema 6 fixture, with a file found through a
#     Finder alias that carries your data (SV-R44). Migration 0008 adds library_links and keeps everything.
DB7="$WORK/data7/library.sqlite"; mkdir -p "$WORK/data7"
cp "$ROOT/tests/fixtures/legacy/library-532f7f9-schema7.sqlite" "$DB7"
SAMPLES7=$(count "$DB7" "SELECT count(*) FROM sample_files")
OUT=$("$APP" --check-database "$DB7") || fail "the packaged app refused a schema-7 library"
echo "$OUT"
echo "$OUT" | grep -q "^schema 7 -> $EXPECT_SCHEMA " || fail "schema-7 library not upgraded to $EXPECT_SCHEMA"
ls "$WORK/data7/backups/"*.sqlite > /dev/null 2>&1 || fail "no backup taken before upgrading the schema-7 library"
[ "$(count "$DB7" "SELECT count(*) FROM sample_files")" = "$SAMPLES7" ] || fail "sample count changed by the schema-7 upgrade"
[ "$(count "$DB7" "SELECT count(*) FROM sample_user WHERE sample_id = 13 AND rating = 5 AND notes = 'found through an alias'")" = "1" ] || fail "your data on the file found through an alias lost in the schema-7 upgrade"
[ "$(count "$DB7" "SELECT count(*) FROM sample_attributes WHERE sample_id = 13 AND attr_key = 'bpm' AND source = 'user_override' AND locked = 1")" = "1" ] || fail "locked tempo lost in the schema-7 upgrade"
[ "$(count "$DB7" "SELECT count(*) FROM warning_acknowledgements WHERE sample_id = 1")" = "2" ] || fail "acknowledgement history lost in the schema-7 upgrade"
[ "$(count "$DB7" "SELECT count(*) FROM collection_items")" = "3" ] || fail "collection items lost in the schema-7 upgrade"
[ "$(count "$DB7" "SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'library_links'")" = "1" ] || fail "the alias table (migration 0008) is missing after the schema-7 upgrade"

# 3. The owner's case: a library already at the current schema opens.
OUT=$("$APP" --check-database "$DB") || fail "the packaged app refused a schema-$EXPECT_SCHEMA library"
echo "$OUT"
echo "$OUT" | grep -q "^schema $EXPECT_SCHEMA -> $EXPECT_SCHEMA " || fail "schema-$EXPECT_SCHEMA library not opened as current"
[ "$(count "$DB" "SELECT count(*) FROM sample_files")" = "$SAMPLES" ] || fail "sample count changed on reopening"

# 4. A newer library is refused and not modified.
NEWER="$WORK/newer/library.sqlite"; mkdir -p "$WORK/newer"
cp "$DB" "$NEWER"
python3 -I -c "import sqlite3, sys; d = sqlite3.connect(sys.argv[1]); d.execute(\"INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (?, 'future', 'x', 'now')\", (int(sys.argv[2]) + 1,)); d.commit(); d.close()" "$NEWER" "$EXPECT_SCHEMA"
H1=$(shasum -a 256 "$NEWER" | cut -d' ' -f1)
if "$APP" --check-database "$NEWER" 2> "$WORK/refused.txt"; then fail "a newer library was opened"; fi
cat "$WORK/refused.txt"
grep -q "newer than this build ($EXPECT_SCHEMA)" "$WORK/refused.txt" || fail "unexpected refusal message"
H2=$(shasum -a 256 "$NEWER" | cut -d' ' -f1)
[ "$H1" = "$H2" ] || fail "the refused library file was modified"
[ ! -d "$WORK/newer/backups" ] || [ -z "$(ls "$WORK/newer/backups")" ] || fail "a backup was written for a refused library"

echo "PASS: packaged app is commit $EXPECT_COMMIT, schema $EXPECT_SCHEMA; upgrades schemas 2, 3, 4, 5, 6 and 7 with a backup, opens schema $EXPECT_SCHEMA, refuses a newer library without changing it"
rm -rf "$WORK"
