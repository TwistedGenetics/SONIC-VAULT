#!/usr/bin/env bash
# One chunk (at most about 10 minutes) of the development runs of set 0.7.0 (final key rule), compared with set 0.6.0.
# Development material only. NEVER fresh11. Usage: devchunk.sh <matrix>... | unit
set -u
cd /home/claude/sv-wt/D
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
out=/tmp/d-dev3/runs4; mkdir -p $out
base=/tmp/d-dev/runs
f10=docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/fresh10-0.6.0/validation.json
echo "start $(date -u +%H:%M:%S) commit $(git rev-parse --short HEAD) dirty $(git status --porcelain | wc -l)"
for m in "$@"; do
  if [ "$m" = unit ]; then
    (cd prototypes/ai-dsp && python3 -m unittest test_key test_pitch test_tempo test_validation_run > $out/unit.log 2>&1); echo "unit exit $?"; continue
  fi
  [ "$m" = fresh11 ] && { echo "refused: fresh11"; exit 9; }
  python3 prototypes/ai-dsp/run_validation.py --matrix $m --version 0.7.0 --out $out/$m-0.7.0 > $out/$m-0.7.0.log 2>&1
  echo "$m 0.7.0 exit $? $(head -1 $out/$m-0.7.0.log)"
  b=$base/$m-0.6.0r/validation.json; [ "$m" = fresh10 ] && b=$f10
  python3 prototypes/ai-dsp/run_validation.py --compare $b $out/$m-0.7.0/validation.json --out $out/$m-ba > /dev/null; echo "$m compare exit $?"
done
echo "end $(date -u +%H:%M:%S)"
