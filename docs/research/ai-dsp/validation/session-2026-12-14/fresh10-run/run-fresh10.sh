#!/usr/bin/env bash
# The single fresh10 run on the frozen set 0.6.0 (Stream D, 14 December 2026). Run ONCE, through the shared slot:
#   /home/claude/lead/svrun.sh fresh10 docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/run-fresh10.sh <freeze commit>
# From a clean clone at the freeze commit. Step 1 checks, with stub methods only, that fresh10's stimuli are the
# committed ones (fingerprint recorded at bc48eff); on a mismatch it stops before any real method sees a stimulus.
# Step 2 runs the real methods once and writes the raw records. Nothing is tuned afterwards.
set -euo pipefail
commit=$1
expected="sha256:d68ef39e5a2f7988a16b6a9b0b7a4d3ff7ea281cc02af2181e9e3fdb44037551 over 581 method calls"
work=/tmp/d-fresh10-run
rm -rf "$work"
git clone -q --no-hardlinks /home/claude/sv-wt/D "$work"
cd "$work"
git checkout -q "$commit"
[ -z "$(git status --porcelain)" ] || { echo "not clean"; exit 2; }
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1
out=docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run
got=$(python3 -I -c "
import sys; sys.path.insert(0, 'prototypes/ai-dsp'); import run_validation as R
print(R.run(quick=False, matrix='fresh10', version='0.6.0', structure_only=True, command='fingerprint check').env['stimulus_fingerprint'])")
echo "stimulus fingerprint: $got"
[ "$got" = "$expected" ] || { echo "fingerprint differs from the committed one: stop, no real method run"; exit 3; }
echo "start $(date -u +%FT%TZ)"
set +e
python3 prototypes/ai-dsp/run_validation.py --matrix fresh10 --version 0.6.0 --out "$out/fresh10-0.6.0" > "$out/fresh10-0.6.0.stdout.txt" 2>&1
rc=$?
set -e
echo "end $(date -u +%FT%TZ) exit $rc"
head -6 "$out/fresh10-0.6.0.stdout.txt"
