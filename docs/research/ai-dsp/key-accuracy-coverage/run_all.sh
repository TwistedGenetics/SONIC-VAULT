#!/usr/bin/env bash
# One key version on all nine used datasets, two processes (both cores of the slot). Usage: run_all.sh OUTDIR VERSION
set -u
here=$(cd "$(dirname "$0")" && pwd); out=$1; v=$2
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
python3 -I "$here/run_key_matrix.py" "$out" "$v" fresh7 fresh10 fresh8 dnb &
python3 -I "$here/run_key_matrix.py" "$out" "$v" fresh11 fresh9 fresh3 original fresh &
wait
