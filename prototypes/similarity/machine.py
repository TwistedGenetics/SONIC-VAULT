"""Records the machine and software a measurement ran on (CLAUDE.md rule 5: no measurement without
its commit, environment and method).

Every benchmark in this directory writes `environment()` into its result file. These are sandbox
numbers, not reference-Mac numbers: the sandbox is a shared 2-core x86-64 Linux VM.
"""
from __future__ import annotations

import os
import platform
import resource
import subprocess
import sys
import time


def _cpu_model() -> str:
    try:
        with open("/proc/cpuinfo", encoding="utf-8") as f:
            for line in f:
                if line.startswith("model name"):
                    return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return platform.processor() or "unknown"


def _mem_total_mib() -> int | None:
    try:
        with open("/proc/meminfo", encoding="utf-8") as f:
            for line in f:
                if line.startswith("MemTotal:"):
                    return int(line.split()[1]) // 1024
    except OSError:
        pass
    return None


def git_commit(path: str) -> str:
    try:
        sha = subprocess.run(["git", "-C", path, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
        dirty = subprocess.run(["git", "-C", path, "status", "--porcelain", "--", "."], capture_output=True, text=True, check=True).stdout.strip()
        return sha + ("-dirty" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def peak_rss_mib() -> float:
    """Peak resident set size of this process so far (Linux reports ru_maxrss in KiB)."""
    return resource.getrusage(resource.RUSAGE_SELF).ru_maxrss / 1024.0


def current_rss_mib() -> float:
    try:
        with open("/proc/self/statm", encoding="utf-8") as f:
            pages = int(f.read().split()[1])
        return pages * os.sysconf("SC_PAGE_SIZE") / (1024.0 * 1024.0)
    except OSError:
        return float("nan")


def environment(extra: dict | None = None) -> dict:
    import numpy
    import scipy
    try:
        import sklearn
        skl = sklearn.__version__
    except ImportError:  # pragma: no cover
        skl = "not installed"
    env = {
        "machine": "sandbox VM (shared with other agents), NOT the reference Mac",
        "cpu": _cpu_model(),
        "logical_cpus": os.cpu_count(),
        "mem_total_mib": _mem_total_mib(),
        "os": platform.platform(),
        "python": sys.version.split()[0],
        "numpy": numpy.__version__,
        "scipy": scipy.__version__,
        "scikit_learn": skl,
        "blas_threads_env": {k: os.environ.get(k) for k in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS")},
        "load_average_at_start": os.getloadavg(),
        "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "git_commit": git_commit(os.path.dirname(os.path.abspath(__file__))),
    }
    if extra:
        env.update(extra)
    return env
