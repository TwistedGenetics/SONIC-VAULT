#!/usr/bin/env bash
# Development matrices with the revised set 0.7.0 (key/0.6.0, tempo/0.7.0, root-note/0.6.0), compared with set 0.6.0
# (the 0.6.0r records of the previous revision for original..fresh9; the committed fresh10 run for fresh10).
# Then the stress null and loop set (snapnull draws) for tempo/0.6.0 against 0.7.0, and the affected unit tests.
# Development material only. NEVER fresh11.
set -u
cd /home/claude/sv-wt/D
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
out=/tmp/d-dev3/runs
base=/tmp/d-dev/runs
f10=docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/fresh10-0.6.0/validation.json
echo "start $(date -u +%H:%M:%S) commit $(git rev-parse --short HEAD) dirty $(git status --porcelain | wc -l)"
for m in original fresh dnb fresh3 fresh4 fresh5 fresh6 fresh7 fresh8 fresh9 fresh10; do
  python3 prototypes/ai-dsp/run_validation.py --matrix $m --version 0.7.0 --out $out/$m-0.7.0 > $out/$m-0.7.0.log 2>&1
  echo "$m 0.7.0 exit $? $(head -1 $out/$m-0.7.0.log)"
  b=$base/$m-0.6.0r/validation.json; [ "$m" = fresh10 ] && b=$f10
  python3 prototypes/ai-dsp/run_validation.py --compare $b $out/$m-0.7.0/validation.json --out $out/$m-ba > /dev/null
  echo "$m compare exit $?"
done
python3 -I /tmp/d-dev3/snapnull3.py /home/claude/sv-wt/D/prototypes/ai-dsp > $out/snapnull3.log 2>&1; echo "snapnull3 exit $?"
cd prototypes/ai-dsp && python3 -m unittest test_key test_pitch test_tempo test_validation_run test_port_parity > $out/unit.log 2>&1; echo "unit exit $?"
echo "end $(date -u +%H:%M:%S)"
