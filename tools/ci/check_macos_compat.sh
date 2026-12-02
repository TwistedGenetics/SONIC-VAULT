#!/usr/bin/env bash
# SV-R01 / D-05 static compatibility check for macOS binaries.
#   1. Every Mach-O slice declares a minimum OS of exactly 13.0 (LC_BUILD_VERSION minos).
#   2. Every linked library is a system library (/usr/lib or /System/Library) or bundled (@rpath,
#      @executable_path, @loader_path): nothing from Homebrew or the build machine.
# This is static evidence only. It does not show the app runs on macOS 13; that needs a run on a
# macOS 13 machine (see docs/phase-1/TESTING-ON-YOUR-MAC.md).
# Usage: check_macos_compat.sh <binary> [<binary> ...]
set -u
expected="13.0"
status=0
for bin in "$@"; do
  if [ ! -f "$bin" ]; then echo "ERROR  $bin: not found"; status=1; continue; fi
  minos=$(otool -l "$bin" | awk '/LC_BUILD_VERSION/{f=1} f && /minos/{print $2; f=0}' | sort -u | tr '\n' ' ')
  archs=$(lipo -archs "$bin" 2>/dev/null)
  if [ "$(echo $minos)" = "$expected" ]; then echo "PASS   $(basename "$bin") [$archs] minos $minos"
  else echo "FAIL   $(basename "$bin") [$archs] minos '$minos' (expected $expected)"; status=1; fi
  while read -r lib; do
    case "$lib" in
      /usr/lib/*|/System/Library/*|@rpath/*|@executable_path/*|@loader_path/*) ;;
      *) echo "FAIL   $(basename "$bin") links a non-system library: $lib"; status=1 ;;
    esac
  done < <(otool -L "$bin" | tail -n +2 | awk '{print $1}')
  echo "       linked: $(otool -L "$bin" | tail -n +2 | awk '{print $1}' | sed 's#.*/##' | tr '\n' ' ')"
done
exit $status
