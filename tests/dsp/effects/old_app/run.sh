#!/usr/bin/env bash
# run.sh <repository> <commit> <empty work folder>: exports the commit, builds probe.cpp with its own modules, runs it. Takes the CMake options of a local build from
# SV_CMAKE_ARGS (dependencies). Nothing in the repository is written. In the shared workspace: svrun.sh <label> run.sh ...
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); repo=$1; commit=$2; work=$3
mkdir -p "$work/src"; git -C "$repo" archive "$commit" | tar -x -C "$work/src"
cp "$here/probe.cpp" "$work/src/sv_old_probe.cpp"
printf '\nadd_executable(sv_old_probe sv_old_probe.cpp)\ntarget_link_libraries(sv_old_probe PRIVATE sv_editor sv_render sv_recipe sv_core)\n' >> "$work/src/CMakeLists.txt"
cmake -S "$work/src" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSV_BUILD_APP=OFF -DSV_BUILD_TESTS=OFF ${SV_CMAKE_ARGS:-} > "$work/configure.log" 2>&1 || { tail -20 "$work/configure.log"; exit 1; }
cmake --build "$work/build" --parallel 2 --target sv_old_probe > "$work/build.log" 2>&1 || { grep -m20 -E "error|FAILED" "$work/build.log"; exit 1; }
echo "== $(git -C "$repo" rev-parse --short "$commit")"; "$work/build/sv_old_probe"
