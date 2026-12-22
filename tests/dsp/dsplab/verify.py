#!/usr/bin/env python3
"""D-57 section 6: measures what Sonic Vault renders and finds, outside its own code.

    python verify.py --dsp-lab-bin DIR --dsp-lab-commit SHA --render TOOL --svault TOOL --work DIR --out results.json

Two sources of truth, never mixed (column "by" of every row):
  DSP-Lab     its released command line, `analyse`, on the exported WAV or on the preview clip written as a WAV; its default
              released configuration, no override. Used only for what it measures: samples, level, dominant frequency, inferred
              fundamental, THD+N, one channel at a time.
  reference   this file: the fixture's own formula, sample by sample; the SQLite file the scan wrote. NOT DSP-Lab.
Limits are fixed here before the run: DSP-Lab's own proposed targets (frequency 0.1 cent, level 0.01 dB) and D-16's THD+N of
-100 dB. A result that is missing is ERROR and never PASS. Exit status 0 only when every row passes.
"""
import argparse
import hashlib
import json
import math
import sqlite3
import subprocess
import sys
from pathlib import Path

import numpy as np

import fixtures as fx

CENTS, DB, THDN, SAMPLE = 0.1, 0.01, -100.0, 2.0 ** -23    # SAMPLE: one step of 24 bits, for float32 against the formula
rows, lab_config = [], {}


def row(area, what, by, expected, got, ok, limit=""):
    verdict = "ERROR" if ok is None else "PASS" if ok else "FAIL"
    rows.append(dict(area=area, what=what, by=by, expected=expected, got=got, limit=limit, verdict=verdict))
    print(f"{verdict:5} {by:9} {area}: {what}: expected {expected}, got {got}")


def read_wav(path):
    """This file's own reader (32-bit float only). Returns frames x channels, rate, chunks."""
    b = path.read_bytes()
    assert b[:4] == b"RIFF" and b[8:12] == b"WAVE"
    p, c = 12, {}
    while p + 8 <= len(b):
        n = int.from_bytes(b[p + 4:p + 8], "little")
        c[b[p:p + 4]] = b[p + 8:p + 8 + n]
        p += 8 + n + n % 2
    f = c[b"fmt "]
    tag, ch, rate, bits = (int.from_bytes(f[i:j], "little") for i, j in ((0, 2), (2, 4), (4, 8), (14, 16)))
    if tag == 0xFFFE:
        tag = int.from_bytes(f[24:26], "little")
    assert (tag, bits) == (3, 32), (tag, bits)
    return np.frombuffer(c[b"data"], "<f4").reshape(-1, ch), rate, c


def lab(a, path, area, what, *, hz=None, rms=None, thdn=False, hint=None, channel="all", peak=None):
    """One DSP-Lab run; every verdict it returns becomes a row, with its own number."""
    groups = ["integrity", "levels"] + (["frequency"] if hz else []) + (["distortion"] if thdn else [])
    cmd = [str(a.dsp_lab_bin / "dsp-lab"), "analyse", str(path), "--metrics", ",".join(groups), "--channel", str(channel), "--json", str(a.work / "lab.json")]
    if hz:
        cmd += ["--expect-frequency", repr(hz), "--tolerance-cents", str(CENTS)]
    if rms is not None:
        cmd += ["--expect-rms-dbfs", repr(rms), "--tolerance-db", str(DB)]
    if thdn:
        cmd += ["--max-thdn-db", str(THDN)]
    if hint:
        cmd += ["--fundamental", repr(hint)]
    (a.work / "lab.json").unlink(missing_ok=True)
    p = subprocess.run(cmd, capture_output=True, text=True)
    if not (a.work / "lab.json").exists():
        return row(area, what, "DSP-Lab", "a report", p.stderr.strip()[-200:] or "none", None)
    d = json.loads((a.work / "lab.json").read_text())
    c = d["measurement_config"]
    lab_config.update(id=c["config_id"], version=c["version"], sha256=c["sha256"], overrides=c["overrides"], lab_version=d["tool"]["version"], environment=d["environment"])
    want = {"INT": ("nan_count", 0, "0 invalid samples"), "LVL": ("rms_dbfs", rms, f"{rms:.4f} dBFS" if rms is not None else None),
            "FRQ": ("dominant_frequency_hz", hz, f"{hz:.6f} Hz" if hz else None), "THD": ("thdn_db", THDN, f"at most {THDN} dB")}
    for r in d["results"]:
        name, value, text = want[r["area"]]
        if value is None:
            continue
        m = {x["metric"]: x["value"] for x in r["metrics"]}
        v = r["verdict"]
        got = m.get(name, m if r["area"] == "THD" else None)
        if r["area"] == "FRQ":        # DSP-Lab judges the fundamental it infers, which need not be the strongest tone
            got = f"fundamental {m.get('fundamental_hz')} Hz ({m.get('fundamental_status')}), strongest tone {m.get('dominant_frequency_hz')} Hz"
        row(area, f"{what}, {r['title']}", "DSP-Lab", text, got,
            True if v == "PASS" else False if v == "FAIL" else None, {"FRQ": f"{CENTS} cent", "LVL": f"{DB} dB"}.get(r["area"], ""))


def render(a, src, name, *opts, rate=fx.RATE):
    p = subprocess.run([str(a.render), str(src), str(a.work / "out"), name, str(rate), *map(str, opts)], capture_output=True, text=True)
    try:
        j = json.loads(p.stdout)
    except ValueError:
        j = dict(export_error=f"no answer: {p.stderr[-200:]}", preview_error="no answer")
    e, v = a.work / "out" / f"{name}.export.wav", a.work / "out" / f"{name}.preview.f32"
    exp = read_wav(e)[0] if "export_error" not in j else None
    pre = np.fromfile(v, "<f4").reshape(-1, j["preview_channels"]) if "preview_error" not in j else None
    if pre is not None:
        fx.write_wav(a.work / "out" / f"{name}.preview.wav", pre, rate=int(rate))
    return j, exp, pre, e, a.work / "out" / f"{name}.preview.wav"


def refused(j):
    return "; ".join(f"{k}: {v}" for k, v in j.items() if k.endswith(("_error", "_message"))) or None


def same(area, what, x, y, limit=0.0):
    """Sample by sample; limit 0 is bit for bit."""
    if x is None or y is None:
        return row(area, what, "reference", "audio", "none", None)
    if x.shape != y.shape:
        return row(area, what, "reference", f"shape {y.shape}", f"{x.shape}", False)
    e = float(np.max(np.abs(x.astype(np.float64) - y.astype(np.float64)))) if x.size else 0.0
    row(area, what, "reference", "identical" if limit == 0 else "the formula", f"largest difference {e:.3g}", e <= limit, "0" if limit == 0 else f"{limit:.3g}")


def db(x):
    return 20 * math.log10(x)


def width(a, f):
    ms = f / "stereo/mid440_side1000.wav"
    n = np.arange(2 * fx.RATE) / fx.RATE
    m, s = fx.MID_AMP * np.sin(2 * np.pi * fx.MID_HZ * n), fx.SIDE_AMP * np.sin(2 * np.pi * fx.SIDE_HZ * n)
    for w in (0.0, 0.5, 1.0, 1.5, 2.0):
        j, e, p, ef, pf = render(a, ms, f"width_{w}", "--width", w)
        rms = db(math.sqrt((fx.MID_AMP ** 2 + (fx.SIDE_AMP * w) ** 2) / 2))
        for path, kind in ((ef, "export"), (pf, "preview")):
            lab(a, path, "width", f"width {w}, {kind}", hz=fx.MID_HZ, rms=rms, thdn=w == 0)
        for x, kind in ((e, "export"), (p, "preview")):
            if x is None:
                same("width", f"width {w}, {kind}", None, None)
                continue
            y = x.astype(np.float64)
            same("width", f"width {w}, {kind}, mid (L+R)/2", (y[:, 0] + y[:, 1]) / 2, m, SAMPLE)
            same("width", f"width {w}, {kind}, side (L-R)/2", (y[:, 0] - y[:, 1]) / 2, w * s, SAMPLE)
        same("width", f"width {w}, preview against export", p, e)
    src = read_wav(ms)[0]
    j, e, p, *_ = render(a, ms, "width_bypassed", "--width", 0.5, "--bypass")
    same("width", "bypassed width 0.5, export against the source", e, src)
    same("width", "bypassed width 0.5, preview against the source", p, src)
    # width 2 with a quieter side: in the file above mid and side are then equally loud, so no tone is dominant
    lo = a.work / "extra" / "ms_low_side.wav"      # its own folder: the renderer refuses to write next to a source
    fx.write_wav(lo, np.stack([m + s / 3, m - s / 3], 1))
    j, e, p, ef, pf = render(a, lo, "width_2.0_low_side", "--width", 2)
    row("width", "width 2.0, side 0.05: both renders made", "reference", "made", refused(j) or "made", True if not refused(j) else None)
    for path, kind in ((ef, "export"), (pf, "preview")):
        lab(a, path, "width", f"width 2.0, side 0.05, {kind}", hz=fx.MID_HZ, rms=db(math.sqrt((fx.MID_AMP ** 2 + (fx.SIDE_AMP * 2 / 3) ** 2) / 2)))
    j, e, p, ef, pf = render(a, ms, "width_0.5_44100", "--width", 0.5, rate=44100)
    lab(a, pf, "width", "width 0.5, preview on a 44.1 kHz device", hz=fx.MID_HZ)
    j, e, p, *_ = render(a, f / "stereo/mid_only.wav", "width_mid_only", "--width", 2)
    same("width", "no side in the source, width 2, export", e, read_wav(f / "stereo/mid_only.wav")[0], SAMPLE)
    j, e, p, *_ = render(a, f / "stereo/side_only.wav", "width_side_only", "--width", 0)
    same("width", "no mid in the source, width 0, export", e, np.zeros_like(src), SAMPLE)
    j, e, p, *_ = render(a, f / "stereo/mono_file.wav", "width_mono", "--width", 0.5)
    for kind in ("export", "preview"):
        row("width", f"width on a mono file, {kind}", "reference", "refused with a code, no audio", j.get(f"{kind}_error", "audio was made"), f"{kind}_error" in j)


def tones(a, f, meta):
    for rel, d in meta.items():
        if not rel.startswith("tones/"):
            continue
        name = Path(rel).stem
        src = read_wav(f / rel)[0]
        rms = db(float(np.sqrt(np.mean(src.astype(np.float64) ** 2))))
        j, e, p, ef, pf = render(a, f / rel, name)
        same("copies", f"{name}, untouched recipe, export", e, src)
        same("copies", f"{name}, untouched recipe, preview", p, src)
        lab(a, ef, "tones", f"{name}, export", hz=d["hz"], rms=rms, thdn=name.startswith("sine"))
    s4 = f / "tones/sine_440.wav"
    src = read_wav(s4)[0]
    level = 0.5 / math.sqrt(2)
    j, e, p, ef, pf = render(a, s4, "gain-6", "--gain", -6)
    lab(a, ef, "edits", "gain -6 dB, export", hz=440.0, rms=db(level) - 6, thdn=True)
    lab(a, pf, "edits", "gain -6 dB, preview", hz=440.0, rms=db(level) - 6, thdn=True)
    for st in (12, -12, 7):
        j, e, p, ef, pf = render(a, s4, f"transpose{st}", "--semitones", st)
        for path, x, kind in ((ef, e, "export"), (pf, p, "preview")):
            if x is None:
                same("edits", f"transpose {st}, {kind}", None, None)
                continue
            cut = a.work / "out" / f"transpose{st}.{kind}.mid.wav"       # the middle 80 %, without the filter's start and end
            fx.write_wav(cut, x[len(x) // 10: -(len(x) // 10)])
            lab(a, cut, "edits", f"transpose {st} semitones, {kind}, middle 80 %", hz=440 * 2 ** (st / 12), thdn=True)
        same("edits", f"transpose {st}, preview against export", p, e)
    j, e, p, *_ = render(a, s4, "reverse", "--reverse")
    same("edits", "reverse, export", e, src[::-1])
    same("edits", "reverse, preview", p, src[::-1])
    j, e, p, *_ = render(a, s4, "region", "--region", 12345, 45678)
    same("boundaries", "region 12345 to 45678, export", e, src[12345:45678])
    same("boundaries", "region 12345 to 45678, preview", p, src[12345:45678])
    j, e, p, ef, _ = render(a, s4, "loop", "--region", 12000, 60000, "--loop", 24000, 48000)
    got = (j.get("loop_start"), j.get("loop_end"))
    row("boundaries", "loop 24000 to 48000 inside region 12000 to 60000, reported", "reference", (12000, 36000), got, got == (12000, 36000), "0 frames")
    if e is None:
        same("boundaries", "loop, export", None, None)
    else:
        same("boundaries", "loop, audio of the export", e, src[12000:60000])
        smpl = read_wav(ef)[2].get(b"smpl")
        at = None if smpl is None else tuple(int.from_bytes(smpl[k:k + 4], "little") for k in (44, 48))
        row("boundaries", "loop points in the file (smpl, last frame included)", "reference", (12000, 35999), at, at == (12000, 35999), "0 frames")
    # SV-ENG-001: the root note assigned in the editor (69), without a transposition, belongs in the same chunk
    j, e, p, ef, _ = render(a, s4, "root", "--root", 69)
    smpl = None if e is None else read_wav(ef)[2].get(b"smpl")
    root = None if smpl is None else int.from_bytes(smpl[12:16], "little")
    row("boundaries", "root note in the file (smpl, MIDI unity note)", "reference", 69, root, root == 69)


def library(a, f, meta):
    base = f / "library"
    dbf = a.work / "library.sqlite"
    for x in a.work.glob("library.sqlite*"):
        x.unlink()
    for c in (["add-library", str(base)], ["scan", "--suggestions"]):
        p = subprocess.run([str(a.svault), "--db", str(dbf), *c], capture_output=True, text=True)
        if p.returncode:
            return row("analysis", " ".join(c[:1]), "reference", "exit 0", (p.stderr or p.stdout)[-300:], None)
    q = sqlite3.connect(f"file:{dbf}?mode=ro", uri=True)
    files = {r[0]: r[1:] for r in q.execute("SELECT rel_path, id, hex(content_hash), hex(audio_hash), embedded_root_midi FROM sample_files")}
    sugg = {}
    for sid, sub, tx, num, ev in q.execute("SELECT sample_id, subject, value_text, value_num, evidence_json FROM assertions WHERE superseded_at IS NULL AND subject IN ('bpm_suggestion','key_suggestion','root_note_suggestion')"):
        sugg[sid, sub.replace("_suggestion", "")] = tx if sub.startswith("key") else num
    stage = {(s, st): (state, d) for s, st, state, d in q.execute("SELECT sample_id, stage, state, detail FROM analysis_stages")}
    for rel, d in meta.items():
        if not rel.startswith("library/"):
            continue
        k, x = rel[len("library/"):], d.get("expect", {})
        if k not in files:
            row("analysis", k, "reference", "in the library", "not found", None)
            continue
        sid = files[k][0]
        # The two triads: key/0.3.0 refuses one held chord on purpose (docs/research/ai-dsp/SURVEY.md line 139: a single chord does
        # not establish a key). The expectation, the chord's own name, was written before the run and is kept: the rows read
        # FAIL, a refusal against our expectation, not a fault of the method.
        for field, sub, st in (("root", "root_note", "root_note"), ("key", "key", "key"), ("bpm", "bpm", "tempo")):
            if field not in x:
                continue
            if (sid, st) not in stage:
                row("analysis", f"{d['note']}, {sub}", "reference", x[field], "stage did not run", None)
                continue
            got, why = sugg.get((sid, sub)), stage[sid, st][1]
            if field == "bpm" and got is not None and x[field] is not None:
                ok = abs(got / x[field] - 1) < 0.01
            elif field == "bpm" and x.get("short") and got is None:
                ok, why = True, f"{why}; a refusal is allowed under 2 s (SV-BETA-007)"
            else:
                ok = got == x[field]
            row("analysis", f"{d['note']}, {sub}", "reference", x[field] if x[field] is not None else "no suggestion", got if got is not None else f"no suggestion ({why})", ok)
        if "embedded" in x:
            row("analysis", f"{d['note']}: the file's own root is kept beside the suggestion", "reference", x["embedded"], files[k][3], files[k][3] == x["embedded"])
    content, audio = {}, {}
    for k, (_, c, h, _) in files.items():
        content.setdefault(c, set()).add(k)
        audio.setdefault(h, set()).add(k)
    exact = sorted(sorted(v) for v in content.values() if len(v) > 1)
    row("duplicates", "exact duplicates (content hash)", "reference", [["copies/item_20.wav", "item_20.wav", "item_21_renamed.wav"]], exact, exact == [["copies/item_20.wav", "item_20.wav", "item_21_renamed.wav"]])
    alike = sorted(sorted(v) for v in audio.values() if len(v) > 1)
    want = [["copies/item_20.wav", "item_20.wav", "item_21_renamed.wav", "item_22.wav"]]
    row("duplicates", "same audio, any metadata (audio hash); distinct notes and unrelated files stay apart", "reference", want, alike, alike == want)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--dsp-lab-bin", type=Path, required=True)
    p.add_argument("--dsp-lab-commit", required=True)
    p.add_argument("--render", type=Path, required=True)
    p.add_argument("--svault", type=Path, required=True)
    p.add_argument("--work", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    a = p.parse_args()
    a.work.mkdir(parents=True, exist_ok=True)
    f = a.work / "fixtures"
    fx.main(f)
    meta = json.loads((f / "fixtures.json").read_text())
    width(a, f)
    tones(a, f, meta)
    library(a, f, meta)
    changed = [r for r, d in meta.items() if hashlib.sha256((f / r).read_bytes()).hexdigest() != d["sha256"]]
    row("sources", f"SHA-256 of all {len(meta)} source files after rendering and scanning", "reference", "unchanged", changed or "unchanged", not changed)
    count = {by: {v: sum(r["by"] == by and r["verdict"] == v for r in rows) for v in ("PASS", "FAIL", "ERROR")} for by in ("DSP-Lab", "reference")}
    a.out.write_text(json.dumps(dict(dsp_lab_commit=a.dsp_lab_commit, dsp_lab=lab_config, counts=count, rows=rows), indent=1, default=str) + "\n")
    print(json.dumps(count))
    return 0 if all(r["verdict"] == "PASS" for r in rows) else 1


if __name__ == "__main__":
    sys.exit(main())
