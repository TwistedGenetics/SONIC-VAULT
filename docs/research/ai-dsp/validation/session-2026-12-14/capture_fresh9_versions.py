"""Replays the historic fresh9 structure test with STUB methods that only record the version argument they receive.
No real method sees a fresh9 stimulus. Stream D, 14 December 2026 (fresh9-verification.md, section 3).

    mkdir -p /tmp/h/c9247633 && git archive 9247633 prototypes/ai-dsp | tar -x -C /tmp/h/c9247633
    python -I capture_fresh9_versions.py /tmp/h/c9247633/prototypes/ai-dsp
"""
import collections
import sys

sys.path.insert(0, sys.argv[1])
import run_validation  # noqa: E402
from unittest import mock  # noqa: E402
from svproto import key as K, pitch as P, tempo as T  # noqa: E402

seen = collections.Counter()


def stub_key(x, sr, **k):
    seen[("key", k.get("version"))] += 1
    return K.KeyResult("stub", "stub", candidates=[])


def stub_tempo(x, sr, **k):
    seen[("tempo", k.get("version"))] += 1
    return T.TempoResult("stub", "stub")


def stub_root(x, sr, **k):
    seen[("root", k.get("version"))] += 1
    return P.RootResult("stub", "stub")


with mock.patch.object(K, "detect_key", stub_key), mock.patch.object(T, "estimate_tempo", stub_tempo), \
        mock.patch.object(P, "root_note", stub_root):
    rep = run_validation.run(quick=True, matrix="fresh9", command="unittest")   # the historic test's call
print(len(rep.records), "records;", dict(seen))
