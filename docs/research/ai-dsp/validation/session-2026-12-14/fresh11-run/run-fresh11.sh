#!/usr/bin/env bash
# The single fresh11 run on the frozen set 0.7.0 (Stream D, 14 December 2026). Run ONCE, through the shared slot, high lane:
#   SV_PRIORITY=high /home/claude/lead/svrun.sh fresh11 docs/research/ai-dsp/validation/session-2026-12-14/fresh11-run/run-fresh11.sh <freeze commit>
# From a clean clone at the freeze commit. Step 1 checks, with stub methods only, that fresh11's stimuli are the
# committed ones (fingerprint recorded at 4f54120); on a mismatch it stops before any real method sees a stimulus.
# Step 2 runs the real methods once and writes the raw records. Nothing is tuned afterwards.
set -euo pipefail
commit=$1
expected="sha256:5900186068afcce234927f511282844c14c81cfa1d8c7e57be4121ec486062e6 over 697 method calls"
work=/tmp/d-fresh11-run
out=docs/research/ai-dsp/validation/session-2026-12-14/fresh11-run
[ ! -e "/home/claude/sv-wt/D/$out/fresh11-0.7.0" ] || { echo "a fresh11 record already exists: stop, fresh11 runs once"; exit 4; }
rm -rf "$work"
git clone -q --no-hardlinks /home/claude/sv-wt/D "$work"
cd "$work"
git checkout -q "$commit"
[ -z "$(git status --porcelain)" ] || { echo "not clean"; exit 2; }
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
got=$(python3 -I -c "
import sys; sys.path.insert(0, 'prototypes/ai-dsp'); import run_validation as R
print(R.run(quick=False, matrix='fresh11', version='0.7.0', structure_only=True, command='fingerprint check').env['stimulus_fingerprint'])")
echo "stimulus fingerprint: $got"
[ "$got" = "$expected" ] || { echo "fingerprint differs from the committed one: stop, no real method run"; exit 3; }
echo "start $(date -u +%FT%TZ)"
set +e
python3 prototypes/ai-dsp/run_validation.py --matrix fresh11 --version 0.7.0 --out "$out/fresh11-0.7.0" > "$out/fresh11-0.7.0.stdout.txt" 2>&1
rc=$?
set -e
echo "end $(date -u +%FT%TZ) exit $rc"
head -6 "$out/fresh11-0.7.0.stdout.txt"
