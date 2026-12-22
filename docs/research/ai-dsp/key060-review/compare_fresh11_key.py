"""Stream D (15 December 2026): fresh11's key records under frozen key versions, for the independent reviewer's key/0.6.0
question (owner question D-1, the lead's Q40).

fresh11 is used: its single run judged set 0.7.0 (key/0.6.0-proto) on 14 December
(validation/session-2026-12-14/fresh11-run). This script judges no revision and changes no method. It regenerates
fresh11's key stimuli with the committed harness code (run_validation.validate_key_fresh11, unchanged) and runs the
frozen Python versions given on the command line, writing one JSON line per record. run() refuses fresh11 on older sets
(FRESH11_NOT_FOR) to keep it untouched before its run; that guard is bypassed here on purpose, because fresh11 is no
longer untouched and nothing is tuned on it. Synthetic material: never real-world accuracy.

Usage: python3 -I compare_fresh11_key.py OUTDIR key/0.3.0-proto key/0.6.0-proto
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "prototypes", "ai-dsp"))
import run_validation as R          # noqa: E402
from svproto import validation as V  # noqa: E402

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for version in sys.argv[2:]:
    R.CFG["key"] = version
    rep = V.Report(title=f"fresh11 key records, {version}", command=" ".join(sys.argv), env={})
    t0 = time.time()
    R.validate_key_fresh11(rep, quick=False)
    name = version.replace("/", "-")
    with open(os.path.join(out, f"{name}.jsonl"), "w") as f:
        for r in rep.records:
            f.write(json.dumps({"test_id": r.test_id, "method": r.method, "expected": r.expected, "measured": r.measured,
                                "verdict": r.verdict, "reason": r.reason}) + "\n")
    print(version, len(rep.records), "records", rep.summaries.get("key"), f"{time.time() - t0:.1f} s", flush=True)
