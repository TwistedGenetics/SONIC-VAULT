"""DSP-Lab-compatible validation records for the Stream D prototypes.

Follows the DSP-Lab validation protocol's minimum report schema (test ID, commits, environment, stimulus,
settings, expected and actual metric, unit, tolerance, reference, verdict, reproduction command,
limitations) and its rules: every record has PASS, FAIL, SKIP or ERROR with a reason; a missing or
non-finite measurement is ERROR, never PASS; non-finite numbers are represented by status, never written as
invalid JSON.

Roles:
    self-check        provisional prototype requirement on generated material; a FAIL or ERROR makes the
                      validation run exit non-zero. Not a product acceptance criterion (those are reviewed
                      by the engineering authority and approved by the owner).
    characterisation  measured and reported, never gating (hard or deliberately ambiguous cases).
"""
from __future__ import annotations

import json
import math
import os
import platform
import subprocess
import sys
from dataclasses import asdict, dataclass, field
from typing import Any, Optional

VERDICTS = ("PASS", "FAIL", "SKIP", "ERROR")
ROLES = ("self-check", "characterisation")


@dataclass
class Record:
    test_id: str
    method: str                      # method version under test, e.g. 'key/0.1.0-proto'
    stimulus: str                    # fixture id and description
    settings: dict
    reference: str                   # where the expected value comes from (always the generator here)
    expected: Any
    measured: Any
    unit: str
    tolerance: str
    verdict: str
    role: str = "self-check"
    reason: str = ""

    def __post_init__(self):
        if self.verdict not in VERDICTS:
            raise ValueError(f"bad verdict {self.verdict}")
        if self.role not in ROLES:
            raise ValueError(f"bad role {self.role}")


def _finite(v) -> bool:
    if v is None:
        return False
    if isinstance(v, (int, float)):
        return math.isfinite(float(v))
    return True


def judge_numeric(expected: float, measured: Optional[float], tolerance: float) -> tuple[str, str]:
    """PASS if |measured - expected| <= tolerance. Missing or non-finite measurement is ERROR."""
    if not _finite(measured):
        return "ERROR", "measurement missing or not finite"
    if not _finite(expected):
        return "ERROR", "reference missing or not finite"
    err = abs(float(measured) - float(expected))
    return ("PASS", f"|error| {err:.6g}") if err <= tolerance else ("FAIL", f"|error| {err:.6g} > {tolerance:g}")


def judge_equal(expected: Any, measured: Any) -> tuple[str, str]:
    """PASS if measured == expected. Missing measurement is ERROR."""
    if measured is None:
        return "ERROR", "measurement missing"
    return ("PASS", "equal") if measured == expected else ("FAIL", f"expected {expected!r}, measured {measured!r}")


def judge_in(allowed: tuple, measured: Any) -> tuple[str, str]:
    if measured is None:
        return "ERROR", "measurement missing"
    return ("PASS", "allowed value") if measured in allowed else ("FAIL", f"{measured!r} not in {allowed!r}")


def json_safe(v):
    """Non-finite floats become explicit status strings (never invalid JSON)."""
    if isinstance(v, float) and not math.isfinite(v):
        return {"status": "nan" if math.isnan(v) else ("+inf" if v > 0 else "-inf")}
    if isinstance(v, dict):
        return {k: json_safe(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [json_safe(x) for x in v]
    if hasattr(v, "item") and callable(v.item):       # numpy scalar
        return json_safe(v.item())
    return v


def environment(repo_dir: str) -> dict:
    import numpy
    import scipy
    try:
        import sklearn
        skv = sklearn.__version__
    except Exception:  # pragma: no cover - reported, not hidden
        skv = "not importable"

    def git(*args):
        try:
            return subprocess.run(["git", "-C", repo_dir, *args], capture_output=True, text=True, check=True).stdout.strip()
        except Exception:
            return None

    commit = git("rev-parse", "HEAD")
    dirty = git("status", "--porcelain")
    return {
        "python": sys.version.split()[0],
        "numpy": numpy.__version__,
        "scipy": scipy.__version__,
        "scikit-learn": skv,
        "platform": platform.platform(),
        "machine": platform.machine(),
        "cpu_count": os.cpu_count(),
        "commit": commit,
        "working_tree_clean": (dirty == "") if dirty is not None else None,
    }


@dataclass
class Report:
    title: str
    command: str
    env: dict
    records: list = field(default_factory=list)
    limitations: list = field(default_factory=list)
    summaries: dict = field(default_factory=dict)

    def add(self, r: Record):
        self.records.append(r)

    def counts(self, role: Optional[str] = None) -> dict:
        c = {v: 0 for v in VERDICTS}
        for r in self.records:
            if role is None or r.role == role:
                c[r.verdict] += 1
        return c

    def gating_ok(self) -> bool:
        """True when no self-check is FAIL or ERROR and at least one self-check ran."""
        sc = [r for r in self.records if r.role == "self-check"]
        return bool(sc) and all(r.verdict in ("PASS", "SKIP") for r in sc)

    def to_json(self) -> str:
        """Valid JSON with one record per line (compact and diff-friendly); never NaN or Infinity."""
        head = json_safe({
            "title": self.title,
            "command": self.command,
            "environment": self.env,
            "counts": {"self-check": self.counts("self-check"), "characterisation": self.counts("characterisation")},
            "summaries": self.summaries,
            "limitations": self.limitations,
        })
        parts = [json.dumps(head, allow_nan=False)[:-1] + ', "records": [']
        recs = [json.dumps(json_safe(asdict(r)), allow_nan=False) for r in self.records]
        parts.append(",\n".join(recs))
        parts.append("]}\n")
        return "\n".join(parts)
