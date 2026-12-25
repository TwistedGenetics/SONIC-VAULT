#!/usr/bin/env bash
# Development matrices with the revised set 0.6.0 (phrase seam 0.98, no grid rule); 0.5.0 records reused. Never fresh10.
set -u
cd /home/claude/sv-wt/D
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
out=/tmp/d-dev/runs
for m in original fresh dnb fresh3 fresh4 fresh5 fresh6 fresh7 fresh8 fresh9; do
  python3 prototypes/ai-dsp/run_validation.py --matrix $m --version 0.6.0 --out $out/$m-0.6.0r > $out/$m-0.6.0r.log 2>&1
  echo "$m 0.6.0r exit $? $(head -1 $out/$m-0.6.0r.log)"
  python3 prototypes/ai-dsp/run_validation.py --compare $out/$m-0.5.0/validation.json $out/$m-0.6.0r/validation.json --out $out/$m-ba-r > /dev/null
done
python3 -I /tmp/d-dev/snapnull.py /home/claude/sv-wt/D/prototypes/ai-dsp > $out/snapnull-r.log 2>&1; echo "snapnull exit $?"
