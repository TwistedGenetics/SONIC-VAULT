#!/bin/sh
# Packages the app bundle as a compressed disk image for testing (§21): the app, a link to
# /Applications and the read-me. The bundle is ad-hoc signed (no Developer ID; see the read-me for
# the one-time Open Anyway step).
# usage: make_dmg.sh APP_BUNDLE OUTDIR VERSION [BUILD_NAME]
#   BUILD_NAME (e.g. "Integrated Beta Test 1") goes into the file name (spaces as hyphens) and the read-me; the
#   volume name stays "SONIC-VAULT VERSION", short.
set -eu
APP="$1"; OUT="$2"; VERSION="$3"; NAME="${4:-}"
HERE=$(cd "$(dirname "$0")" && pwd)
STAGE="$(mktemp -d)/SONIC-VAULT"
mkdir -p "$STAGE" "$OUT"
cp -R "$APP" "$STAGE/"
BUNDLE="$STAGE/$(basename "$APP")"
codesign --force --deep --sign - "$BUNDLE"
codesign --verify --deep --strict --verbose=1 "$BUNDLE"
ln -s /Applications "$STAGE/Applications"
{
  echo "Build: $VERSION${NAME:+, $NAME} (git commit $(git rev-parse HEAD 2>/dev/null || echo unknown)), $(date -u '+%Y-%m-%d %H:%M UTC')"
  echo "Requires: macOS 13 Ventura or later, Apple Silicon (arm64). This build does not run on Intel Macs."
  echo
  cat "$HERE/READ-ME-FIRST.txt"
} > "$STAGE/Read me first.txt"
# SONIC-VAULT-<version>[-<name>]-<commit>-macOS.dmg: the name right after the version number (VERSION is "0.2.0-<commit>")
BASE="${VERSION%%-*}"
DMG="$OUT/SONIC-VAULT-$BASE${NAME:+-$(printf '%s' "$NAME" | tr ' ' '-')}${VERSION#"$BASE"}-macOS.dmg"
rm -f "$DMG"
# hdiutil sometimes fails with "Resource temporarily unavailable" while the system scans a new
# image (seen on GitHub's macOS runners), so each step is retried a few times.
retry() { n=0; until "$@"; do n=$((n + 1)); [ "$n" -ge 5 ] && return 1; echo "retrying in 5 s: $*"; sleep 5; done; }
retry hdiutil create -volname "SONIC-VAULT $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"
retry hdiutil verify "$DMG"
shasum -a 256 "$DMG"
