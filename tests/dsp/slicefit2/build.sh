#!/bin/sh
# build.sh OUT     builds the evaluation tool against the product's own source files (tool.cpp)
set -e
r=$(cd "$(dirname "$0")/../../.." && pwd)
c++ -std=c++20 -O2 -ffp-contract=off $(grep -q "int version" "$r/modules/sv_dsp/include/sv/dsp/SliceFit.h" && echo -DSV_SLICEFIT_VERSIONS) \
  -I"$r/modules/sv_core/include" -I"$r/modules/sv_dsp/include" -I"$r/tests/streams/editor" "$r/tests/dsp/slicefit2/tool.cpp" "$r/modules/sv_dsp/src/SliceFit.cpp" "$r/modules/sv_dsp/src/Fades.cpp" "$r/modules/sv_dsp/src/DetMath.cpp" -o "$1"
