#!/usr/bin/env bash
# gate.sh <repository> <commit> <empty work folder> [new]: exports the commit, builds gate.cpp with its own modules; "new" also builds make and render. CMake options of a
# local build (dependencies, launcher) from SV_CMAKE_ARGS. Nothing in the repository is written. The program is <work>/build/sv_effects_gate.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); repo=$1; commit=$2; work=$3
mkdir -p "$work/src"; git -C "$repo" archive "$commit" | tar -x -C "$work/src"
cp "$here/gate.cpp" "$work/src/sv_effects_gate.cpp"
{ printf '\nadd_executable(sv_effects_gate sv_effects_gate.cpp)\ntarget_link_libraries(sv_effects_gate PRIVATE sv_editor sv_export sv_export_app sv_virtual sv_library sv_render sv_recipe sv_db sv_audio_io sv_core)\n'
  if [ "${4:-}" = new ]; then echo 'target_compile_definitions(sv_effects_gate PRIVATE SV_GATE_NEW=1)'; fi; } >> "$work/src/CMakeLists.txt"
cmake -S "$work/src" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSV_BUILD_APP=OFF -DSV_BUILD_TESTS=OFF ${SV_CMAKE_ARGS:-} > "$work/configure.log" 2>&1 || { tail -20 "$work/configure.log"; exit 1; }
cmake --build "$work/build" --parallel 2 --target sv_effects_gate > "$work/build.log" 2>&1 || { grep -m20 -E "error|FAILED" "$work/build.log"; exit 1; }
echo "$(git -C "$repo" rev-parse --short "$commit"): $work/build/sv_effects_gate"
