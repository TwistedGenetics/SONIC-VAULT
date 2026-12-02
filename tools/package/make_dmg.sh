#!/bin/sh
# Packages the app bundle as a compressed disk image for testing (§21): the app, a link to
# /Applications and the read-me. The bundle is ad-hoc signed (no Developer ID; see the read-me for
# the one-time Open Anyway step).
# usage: make_dmg.sh APP_BUNDLE OUTDIR VERSION
set -eu
APP="$1"; OUT="$2"; VERSION="$3"
HERE=$(cd "$(dirname "$0")" && pwd)
STAGE="$(mktemp -d)/SONIC-VAULT"
mkdir -p "$STAGE" "$OUT"
cp -R "$APP" "$STAGE/"
BUNDLE="$STAGE/$(basename "$APP")"
codesign --force --deep --sign - "$BUNDLE"
codesign --verify --deep --strict --verbose=1 "$BUNDLE"
ln -s /Applications "$STAGE/Applications"
{
  echo "Build: $VERSION (git commit $(git rev-parse HEAD 2>/dev/null || echo unknown)), $(date -u '+%Y-%m-%d %H:%M UTC')"
  echo "Requires: macOS 13 Ventura or later, Apple Silicon (arm64). This build does not run on Intel Macs."
  echo
  cat "$HERE/READ-ME-FIRST.txt"
} > "$STAGE/Read me first.txt"
DMG="$OUT/SONIC-VAULT-$VERSION-macOS.dmg"
rm -f "$DMG"
# hdiutil sometimes fails with "Resource temporarily unavailable" while the system scans a new
# image (seen on GitHub's macOS runners), so each step is retried a few times.
retry() { n=0; until "$@"; do n=$((n + 1)); [ "$n" -ge 5 ] && return 1; echo "retrying in 5 s: $*"; sleep 5; done; }
retry hdiutil create -volname "SONIC-VAULT $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"
retry hdiutil verify "$DMG"
shasum -a 256 "$DMG"
