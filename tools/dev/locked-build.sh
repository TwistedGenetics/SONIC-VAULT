#!/usr/bin/env bash
# Runs a build or test command under one machine-wide lock (D-29, parallel development sandbox).
# The development sandbox has 2 cores and 7 GB of memory; several C++ builds at once run it out of
# memory. Every agent wraps its cmake/ctest commands in this script, so they run one at a time.
#   tools/dev/locked-build.sh cmake --build build/local -j2 --target sv_tests_editor
# The lock is a file outside every worktree. Waiting is reported, so a long wait is visible.
set -euo pipefail
LOCK="${SV_BUILD_LOCK:-/home/claude/.sv-build.lock}"
exec 9>"$LOCK"
if ! flock -n 9; then
  echo "[locked-build] waiting for another build to finish ($(date -u +%H:%M:%S)Z)" >&2
  flock 9
fi
echo "[locked-build] running: $*" >&2
"$@"
