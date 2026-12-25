#!/bin/sh
# ADR-0038: the audition engine of commit OLD and of this tree, the same script, bit for bit.   usage: compare_engines.sh OLD WORKDIR [2|1: only outputs with that many channels]
set -e
R="$(cd "$(dirname "$0")/../../../.." && pwd)"; W="$2"; mkdir -p "$W/old"
git -C "$R" archive "$1" modules/sv_engine modules/sv_core | tar -x -C "$W/old"
for v in old new; do
  [ $v = old ] && T="$W/old" || T="$R"
  c++ -std=c++20 -O2 -DNDEBUG -I"$T/modules/sv_engine/include" -I"$T/modules/sv_core/include" "$R/tests/dsp/width/engine/scenario.cpp" "$T/modules/sv_engine/src/Audition.cpp" "$T/modules/sv_core/src/Realtime.cpp" -o "$W/$v-engine" -lpthread -ldl
  "$W/$v-engine" "$W/$v.bin" $3; sha256sum "$W/$v.bin" 2>/dev/null || shasum -a 256 "$W/$v.bin"
done
cmp "$W/old.bin" "$W/new.bin" && echo "the same, bit for bit"
