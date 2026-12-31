#!/bin/sh
# build.sh OUT_DIR     the three small evaluation tools: tool (../slicefit2/build.sh), events, clean. No product build.
set -e
r=$(cd "$(dirname "$0")/../../.." && pwd); mkdir -p "$1"
sh "$r/tests/dsp/slicefit2/build.sh" "$1/tool"
for t in slicefit2/events slicefit77/clean; do c++ -std=c++20 -O2 -ffp-contract=off -I"$r/modules/sv_core/include" -I"$r/modules/sv_dsp/include" -I"$r/tests/streams/editor" "$r/tests/dsp/$t.cpp" -o "$1/$(basename $t)"; done
