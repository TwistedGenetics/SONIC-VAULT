"""Embedding adapters for the D-13 evaluation. Every adapter reports its model id (name, version, weights SHA-256,
preprocessing version) and runtime, the C2 provenance fields (modules/sv_ml/include/sv/ml/Embedding.h)."""
from __future__ import annotations

import hashlib
import math
import time

import numpy as np

from . import manifest as M


class EmbeddingAdapter:
    name = version = weights_sha256 = preprocessing_version = ""
    dims = 0
    runtime = {"runtime": "", "execution_provider": "", "precision": ""}
    load_seconds = 0.0
    model_bytes = 0

    def embed(self, pcm: np.ndarray, sr: int) -> np.ndarray:   # pragma: no cover - interface
        raise NotImplementedError

    def model_id(self) -> dict:
        return {"name": self.name, "version": self.version, "weights_sha256": self.weights_sha256,
                "preprocessing_version": self.preprocessing_version, "dims": self.dims}


class DummyAdapter(EmbeddingAdapter):
    """Deterministic 32-band log-energy embedding (no model, tests only): FFT power in log-spaced bands from 40 Hz
    to min(16 kHz, 0.45 sr), log10, centred, L2-normalised. Never a real result."""
    name, version, dims = "sv-test-band-energy-py", "1.0-test", 32
    preprocessing_version = "mono-mean+fft-bands32-40hz-16khz+log10-centred/1"
    runtime = {"runtime": "numpy", "execution_provider": "cpu", "precision": "fp64"}

    def __init__(self):
        t0 = time.perf_counter()
        self.weights_sha256 = hashlib.sha256(f"{self.name}\n{self.version}\n{self.preprocessing_version}".encode()).hexdigest()
        self.load_seconds = time.perf_counter() - t0

    def embed(self, pcm: np.ndarray, sr: int) -> np.ndarray:
        x = np.asarray(pcm, dtype=float)
        if x.ndim > 1:
            x = x.mean(axis=1)
        if not len(x) or not np.all(np.isfinite(x)) or np.max(np.abs(x)) < 1e-6:
            raise ValueError("silent, empty or non-finite input")
        n = 1 << int(math.ceil(math.log2(max(len(x), 64))))
        p = np.abs(np.fft.rfft(x * np.hanning(len(x)), n)) ** 2
        f = np.fft.rfftfreq(n, 1.0 / sr)
        hi = min(16000.0, 0.45 * sr)
        edges = 40.0 * (hi / 40.0) ** (np.arange(self.dims + 1) / self.dims)
        e = np.array([p[(f >= a) & (f < b)].sum() for a, b in zip(edges[:-1], edges[1:])])
        v = np.log10(e / len(x) + 1e-20)
        v -= v.mean()
        nrm = np.linalg.norm(v)
        if nrm == 0:
            raise ValueError("flat band energies")
        return v / nrm


class OnnxAdapter(EmbeddingAdapter):
    """ONNX Runtime adapter for the D-13 runs on the reference Mac (CoreML or CPU execution provider). The model
    folder is verified against its manifest (SHA-256 of every file) BEFORE onnxruntime is imported or anything
    is loaded, and the session is created from the bytes that were hashed. onnxruntime is deliberately not in
    requirements.txt: it is installed only after its dependency and licence register rows are accepted.

    Model-specific input conventions (sample rate, window, hop, pooling) come from the manifest; a model whose
    graph needs more than a mono float32 window of shape (1, samples) needs its own subclass (D-13 work)."""

    def __init__(self, model_dir: str, provider: str = "CPUExecutionProvider"):
        m = M.verify_folder(model_dir)
        if m["role"] != "embedding":
            raise ValueError("not an embedding model")
        if m["runtime"].get("format") != "onnx":
            raise ValueError(f"runtime.format is {m['runtime'].get('format')!r}, not 'onnx'")
        try:
            import onnxruntime as ort  # noqa: F401 - local import, absent unless the owner installs it
        except ImportError as exc:
            raise RuntimeError("onnxruntime is not installed; it is added only after the dependency and licence "
                               "registers accept it (docs/research/ai-dsp/SURVEY.md section 12)") from exc
        path = f"{model_dir}/{m['files'][0]['path']}"
        with open(path, "rb") as f:
            blob = f.read()
        if hashlib.sha256(blob).hexdigest() != m["files"][0]["sha256"]:
            raise ValueError("the model file changed after verification")
        t0 = time.perf_counter()
        self.session = ort.InferenceSession(blob, providers=[provider])
        self.load_seconds = time.perf_counter() - t0
        self.manifest = m
        self.name, self.version = m["name"], m["version"]
        self.weights_sha256 = M.weights_sha256(m)
        self.preprocessing_version = m["preprocessing_version"] + f"+ort-{provider}"
        self.dims = int(m["output"]["dims"])
        self.model_bytes = sum(e["bytes"] for e in m["files"])
        self.runtime = {"runtime": f"onnxruntime/{ort.__version__}", "execution_provider": provider,
                        "precision": m["runtime"].get("precision", "")}

    def embed(self, pcm: np.ndarray, sr: int) -> np.ndarray:  # pragma: no cover - needs a real model
        from math import gcd

        from scipy.signal import resample_poly
        x = np.asarray(pcm, dtype=float)
        if x.ndim > 1:
            x = x.mean(axis=1)
        target = int(self.manifest["input"]["sample_rate"])
        if sr != target:
            g = gcd(sr, target)
            x = resample_poly(x, target // g, sr // g)
        win = max(1, int(self.manifest["input"]["window_s"] * target))
        hop = max(1, int(self.manifest["input"]["hop_s"] * target)) or win
        if len(x) < win:
            x = np.pad(x, (0, win - len(x)))
        outs = []
        name = self.session.get_inputs()[0].name
        for s in range(0, len(x) - win + 1, hop):
            outs.append(self.session.run(None, {name: x[s:s + win][None, :].astype(np.float32)})[0].reshape(-1))
        v = np.mean(outs, axis=0)
        return v / max(np.linalg.norm(v), 1e-12)
