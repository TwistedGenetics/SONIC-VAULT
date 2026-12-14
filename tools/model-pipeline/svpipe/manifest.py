"""Model manifests: the same format and rules as the C++ registry (modules/sv_ml/src/Registry.cpp,
parseManifest), so a manifest built here installs there. Manifest format version 1."""
from __future__ import annotations

import hashlib
import json
import math
import os
import re

MANIFEST_VERSION = 1
ROLES = ("embedding", "text_embedding", "head", "personal_head", "tagger", "beats", "pitch")
TOP_LEVEL = ("manifest_version", "name", "version", "role", "files", "licence", "input", "output",
             "preprocessing_version", "runtime", "signature")
_SAFE = re.compile(r"^[A-Za-z0-9._-]{1,128}$")


def safe_name(s) -> bool:
    return isinstance(s, str) and bool(_SAFE.match(s)) and s not in (".", "..")


def safe_relative_path(p) -> bool:
    if not isinstance(p, str) or not p or len(p) > 512 or p.startswith("/") or "\\" in p or ":" in p:
        return False
    if p == "manifest.json":
        return False
    return all(seg and seg not in (".", "..") and safe_name(seg) for seg in p.split("/"))


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _integral(v) -> bool:
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and float(v).is_integer()


def problems(m) -> list:
    """Every rule the C++ parseManifest applies; an empty list means valid."""
    out = []
    if not isinstance(m, dict):
        return ["the manifest is not a JSON object"]
    out += [f"unknown field '{k}'" for k in m if k not in TOP_LEVEL]
    if m.get("manifest_version") != MANIFEST_VERSION:
        out.append(f"manifest_version must be {MANIFEST_VERSION}")
    if not safe_name(m.get("name")):
        out.append("name must be 1-128 characters of A-Z a-z 0-9 . _ -")
    if not safe_name(m.get("version")):
        out.append("version must be 1-128 characters of A-Z a-z 0-9 . _ -")
    if m.get("role") not in ROLES:
        out.append(f"unknown role {m.get('role')!r}")
    files = m.get("files")
    if not isinstance(files, list) or not files:
        out.append("files must be a non-empty array")
    else:
        seen = set()
        for f in files:
            p = f.get("path") if isinstance(f, dict) else None
            if not safe_relative_path(p):
                out.append(f"unsafe file path {p!r}")
            elif p in seen:
                out.append(f"file listed twice: {p}")
            seen.add(p)
            sha = f.get("sha256") if isinstance(f, dict) else None
            if not (isinstance(sha, str) and re.fullmatch(r"[0-9a-f]{64}", sha)):
                out.append(f"sha256 of {p} must be 64 lower-case hex digits")
            b = f.get("bytes") if isinstance(f, dict) else None
            if not _integral(b) or b < 0:
                out.append(f"bytes of {p} must be a non-negative integer")
    lic = m.get("licence")
    if not isinstance(lic, dict) or not lic.get("code") or not lic.get("weights"):
        out.append("licence.code and licence.weights are required (SPDX identifiers)")
    inp = m.get("input")
    if not isinstance(inp, dict) or not (isinstance(inp.get("sample_rate"), (int, float)) and inp.get("sample_rate", 0) > 0) \
            or not _integral(inp.get("channels")) or inp.get("channels", 0) < 1 \
            or inp.get("window_s", 0) < 0 or inp.get("hop_s", 0) < 0:
        out.append("input needs sample_rate > 0, an integer channels >= 1 and non-negative window_s and hop_s")
    outp = m.get("output")
    if not isinstance(outp, dict):
        out.append("output must be an object")
    else:
        dims = outp.get("dims", 0)
        if m.get("role") in ("embedding", "text_embedding") and not (_integral(dims) and dims > 0):
            out.append("an embedding model needs output.dims > 0")
    if not m.get("preprocessing_version"):
        out.append("preprocessing_version is required")
    rt = m.get("runtime")
    if not isinstance(rt, dict) or not rt.get("format"):
        out.append("runtime.format is required")
    return out


def build(folder: str, files: list, *, name: str, version: str, role: str, licence: dict, input: dict,
          output: dict, preprocessing_version: str, runtime: dict) -> dict:
    """A manifest for files (paths relative to folder) with their SHA-256 and sizes. Raises ValueError with
    the problems when the result would not install."""
    m = {"manifest_version": MANIFEST_VERSION, "name": name, "version": version, "role": role,
         "files": [{"path": p, "sha256": sha256_file(os.path.join(folder, p)),
                    "bytes": os.path.getsize(os.path.join(folder, p))} for p in files],
         "licence": licence, "input": input, "output": output,
         "preprocessing_version": preprocessing_version, "runtime": runtime}
    bad = problems(m)
    if bad:
        raise ValueError("; ".join(bad))
    return m


def write(folder: str, manifest: dict) -> str:
    path = os.path.join(folder, "manifest.json")
    with open(path, "w") as f:
        json.dump(manifest, f, indent=1, sort_keys=True)
        f.write("\n")
    return path


def verify_folder(folder: str) -> dict:
    """Loads folder/manifest.json, checks its rules and every file's size and SHA-256; returns the manifest.
    Raises ValueError on any problem (the pipeline never loads a model that does not verify)."""
    with open(os.path.join(folder, "manifest.json")) as f:
        m = json.load(f)
    bad = problems(m)
    if bad:
        raise ValueError("; ".join(bad))
    for e in m["files"]:
        p = os.path.join(folder, e["path"])
        if os.path.islink(p) or not os.path.isfile(p):
            raise ValueError(f"{e['path']} is missing, a link or not a regular file")
        if os.path.getsize(p) != e["bytes"]:
            raise ValueError(f"{e['path']}: size differs from the manifest")
        if sha256_file(p) != e["sha256"]:
            raise ValueError(f"{e['path']}: SHA-256 differs from the manifest")
    return m


def weights_sha256(m: dict) -> str:
    """The C2 ModelId.weightsSha256, as the C++ registry defines it."""
    if len(m["files"]) == 1:
        return m["files"][0]["sha256"]
    joined = "".join(f"{e['path']}\t{e['sha256']}\n" for e in m["files"])
    return hashlib.sha256(joined.encode()).hexdigest()
