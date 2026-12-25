#!/bin/sh
# ADR-0039: the audition engine alone under ThreadSanitizer while its output changes between two channels and one.   usage: run_tsan.sh WORKDIR
set -e
R="$(cd "$(dirname "$0")/../../../.." && pwd)"; mkdir -p "$1"
c++ -std=c++20 -O1 -g -fsanitize=thread -I"$R/modules/sv_engine/include" -I"$R/modules/sv_core/include" "$R/tests/dsp/width/engine/device_change.cpp" "$R/modules/sv_engine/src/Audition.cpp" "$R/modules/sv_core/src/Realtime.cpp" -o "$1/device_change" -lpthread -ldl
TSAN_OPTIONS="exitcode=66" "$1/device_change" && echo "ThreadSanitizer: no report"
