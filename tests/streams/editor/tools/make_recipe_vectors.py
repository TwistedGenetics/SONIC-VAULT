#!/usr/bin/env python3
"""Independent reference vectors for sv_recipe (Stream C).

Everything here comes from Python, the JSON Schema validator (`jsonschema`, Draft 2020-12) and the
Phase 0 checker (tools/phase0/check_schemas.py: canonical_json and semantic_errors). Nothing is taken
from the C++ implementation, so the C++ tests compare against an independent reference.

Writes three files into tests/streams/editor/data/:
  number_repr.json      doubles (as IEEE-754 bit patterns) and CPython's repr() of each, which is what
                        json.dumps writes for a float: the canonical number text.
  recipe_canonical.json for every valid example recipe: the canonical JSON and its SHA-256, after
                        schema-typed number normalisation (members whose schema type is "number" are
                        held as floats, integral values of "integer" members as ints; see
                        coerce_numbers), and the Phase 0 raw hash for comparison.
  recipe_corpus.json    mutated recipes (valid and invalid), each labelled by jsonschema plus the
                        Phase 0 semantic rules, with the canonical form and hash of the valid ones.

Usage: python3 tests/streams/editor/tools/make_recipe_vectors.py
"""
from __future__ import annotations

import copy
import hashlib
import importlib.util
import json
import math
import random
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
DATA = Path(__file__).resolve().parents[1] / "data"
SCHEMA = json.loads((ROOT / "schema" / "recipe.schema.json").read_text(encoding="utf-8"))

spec = importlib.util.spec_from_file_location("check_schemas", ROOT / "tools" / "phase0" / "check_schemas.py")
phase0 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(phase0)

from jsonschema import Draft202012Validator  # noqa: E402

VALIDATOR = Draft202012Validator(SCHEMA)


# ----------------------------------------------------------------------------- number text
def bits(x: float) -> str:
    return struct.pack(">d", x).hex()


def number_vectors() -> list[list[str]]:
    rnd = random.Random(20261201)
    values: list[float] = [0.0, 1.0, -1.0, 0.1, 0.2, 0.3, 0.5, 2.5, -9.0, 136.0, 170.0, 174.0, 0.85, 0.4,
                           1e-4, 1e-5, 1.5e-5, 9.999e-5, 1e15, 1e16, 1.5e16, 123456789012345.6, 1234567890123456.7,
                           9007199254740992.0, 9007199254740993.0, 1e21, 1e22, 1e100, 1e300, 1.7976931348623157e308,
                           5e-324, 2.2250738585072014e-308, 2.2250738585072009e-308, 1e-310, 0.1 + 0.2, 1 / 3, 2 / 3,
                           math.pi, math.e, 100.0, 1000.0, 1e6, 1e7, 48000.0, 44100.0, 22.05, -96.0, 48.0, -0.5,
                           -1.0e-7, 3.0e-5, 0.0001, 0.001, 0.01, 12345.678, -70.0, -20.0, 0.05, 20.0, 999.0]
    # every power of two in the double range: the shortest round-trip digits are hardest where the
    # gap to the next lower double is half the gap above
    values += [math.ldexp(1.0, e) for e in range(-1074, 1024)]
    values += [math.ldexp(1.0, e) * 1.5 for e in range(-1000, 1000, 7)]
    # neighbours of powers of ten
    for e in range(-30, 31):
        v = 10.0 ** e
        values += [v, math.nextafter(v, math.inf), math.nextafter(v, -math.inf)]
    # user-like decimals (what a recipe holds)
    for _ in range(1500):
        values.append(round(rnd.uniform(-100, 100), rnd.randint(0, 6)))
    # arbitrary doubles
    for _ in range(1200):
        values.append(struct.unpack(">d", rnd.getrandbits(64).to_bytes(8, "big"))[0])
    for _ in range(500):
        values.append(rnd.uniform(-1, 1) * 10.0 ** rnd.randint(-12, 20))
    out, seen = [], set()
    for i, v in enumerate(values):
        if not math.isfinite(v):
            continue
        for x in ((v, -v) if i % 4 == 0 else (v,)):
            b = bits(x)
            if b in seen:
                continue
            seen.add(b)
            out.append([b, repr(x)])
    return out


# ----------------------------------------------------------------------------- schema-typed numbers
def resolve(node: dict) -> dict:
    while isinstance(node, dict) and "$ref" in node and len(node) == 1:
        ref = node["$ref"]
        assert ref.startswith("#/$defs/"), ref
        node = SCHEMA["$defs"][ref[len("#/$defs/"):]]
    return node


def coerce_numbers(instance, node):
    """Returns a copy in which every value whose schema type is "number" is a float (json.loads turns
    `0` into int 0 and `0.0` into float 0.0; the schema treats them as the same number). Walks the
    schema itself ($ref, allOf, oneOf, properties, items), independently of any C++ code."""
    node = resolve(node)
    if isinstance(node, bool):
        return instance
    if "oneOf" in node:
        matches = [b for b in node["oneOf"] if Draft202012Validator(dict(resolve(b), **{"$defs": SCHEMA["$defs"]})).is_valid(instance)]
        if len(matches) == 1:
            return coerce_numbers(instance, matches[0])
        return instance
    types = node.get("type")
    if isinstance(types, str):
        types = [types]
    is_num = isinstance(instance, (int, float)) and not isinstance(instance, bool)
    if types and "number" in types and is_num and isinstance(instance, int):
        return float(instance)
    # members typed "integer" (or an enum of integers) accept 12.0 as the integer 12 (JSON Schema
    # 2020-12); the typed canonical form writes them as integers
    int_enum = "enum" in node and all(isinstance(e, int) and not isinstance(e, bool) for e in node["enum"])
    if ((types and "integer" in types) or int_enum) and is_num and isinstance(instance, float) and instance.is_integer():
        return int(instance)
    props = {}
    for sub in node.get("allOf", []):
        props.update(resolve(sub).get("properties", {}))
    props.update(node.get("properties", {}))
    if isinstance(instance, dict) and props:
        return {k: (coerce_numbers(v, props[k]) if k in props and isinstance(props[k], dict) else v) for k, v in instance.items()}
    if isinstance(instance, list) and "items" in node:
        return [coerce_numbers(v, node["items"]) for v in instance]
    return instance


def canonical(obj) -> str:
    return phase0.canonical_json(coerce_numbers(obj, SCHEMA)).decode("utf-8")


def verdict(obj) -> tuple[bool, str]:
    errs = [e.message for e in VALIDATOR.iter_errors(obj)]
    if errs:
        return False, "schema: " + errs[0][:160]
    try:
        sem = phase0.semantic_errors(obj)
    except Exception as e:  # the Phase 0 rules assume a schema-valid document
        return False, f"semantic check raised {e!r}"
    if sem:
        return False, "semantic: " + sem[0][:160]
    return True, ""


# ----------------------------------------------------------------------------- mutations
DELETE = object()


def mutate(doc: dict, path: str, value):
    d = copy.deepcopy(doc)
    parts = [p for p in path.split("/") if p]
    cur = d
    for p in parts[:-1]:
        cur = cur[int(p)] if isinstance(cur, list) else cur[p]
    last = parts[-1]
    if isinstance(cur, list):
        if value is DELETE:
            del cur[int(last)]
        else:
            cur[int(last)] = value
    elif value is DELETE:
        cur.pop(last, None)
    else:
        cur[last] = value
    return d


UUID_A = "11111111-2222-4333-8444-555555555555"
UUID_B = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"


def fx(kind: str, params: dict, uid=UUID_A, **extra) -> dict:
    algo = {"filter": "tg.svf/1", "eq": "tg.eq/1", "compressor": "tg.comp/1", "saturation": "tg.sat/1",
            "soft_clip": "tg.clip/1", "transient_shaper": "tg.transient/1", "stereo_width": "tg.width/1",
            "vintage_sampler": "tg.eracrush/1"}[kind]
    e = {"id": uid, "type": kind, "bypass": False, "algorithm": algo, "params": params}
    e.update(extra)
    return e


FILTER = {"shape": "lowpass", "cutoff_hz": 900.0, "resonance": 0.2, "slope_db_oct": 24}
EQ = {"bands": [{"kind": "peak", "freq_hz": 1000.0, "gain_db": 3.0, "q": 0.7}]}
COMP = {"threshold_db": -12.0, "ratio": 4.0, "attack_ms": 5.0, "release_ms": 80.0, "knee_db": 6.0, "makeup_db": 2.0}
SAT = {"model": "tape", "drive_db": 18.0, "mix": 0.85, "output_db": -9.0, "oversampling": 4}
CLIP = {"ceiling_dbfs": -1.0, "knee": 0.4, "oversampling": 4}
TRANS = {"attack_db": 6.0, "sustain_db": -3.0}
WIDTH = {"width": 1.5}
VINT = {"machine": "sp1200", "drive": 0.3, "mix": 1.0}


def mutations() -> list[tuple[str, str, str, object]]:
    """(name, base example, JSON pointer, new value or DELETE). Verdicts come from jsonschema and the
    Phase 0 rules, not from this list."""
    m: list[tuple[str, str, str, object]] = []
    F = "reese_fsharp.json"
    B = "break_think_136_to_170_akai.json"
    add = lambda name, path, value, base=F: m.append((name, base, path, value))
    # top level
    add("format wrong", "/format", "tg.sonicvault.recipe2")
    add("schema_version 1.2.3", "/schema_version", "1.2.3")
    add("schema_version 2.0.0", "/schema_version", "2.0.0")
    add("schema_version not semver", "/schema_version", "1.0")
    add("unknown top-level member", "/extra", 1)
    add("metadata_out absent", "/metadata_out", DELETE)
    add("metadata_out unknown member", "/metadata_out/write_bpm", True)
    add("metadata_out partial", "/metadata_out", {"write_tempo": True})
    add("level missing", "/level", DELETE)
    # engine
    add("render_version prerelease", "/engine/render_version", "0.2.0-beta.1")
    add("render_version bad", "/engine/render_version", "v0.1")
    add("resampler id bad", "/engine/algorithms/resampler", "Kaiser")
    add("resampler id dotted version", "/engine/algorithms/resampler", "tg.sinc.kaiser/1.2.3")
    add("stretcher absent", "/engine/algorithms/stretcher", DELETE)
    add("fft present", "/engine/algorithms/fft", "pffft/1")
    add("resampler missing", "/engine/algorithms/resampler", DELETE)
    add("algorithms unknown", "/engine/algorithms/dither", "tg.tpdf/1")
    # source
    add("uuid upper case", "/source/sample_uuid", "4BF21DA7-2D14-5401-B704-60A0EAA88772")
    add("audio_hash short", "/source/audio_hash", "xxh3-128:5f2c")
    add("audio_hash sha prefix", "/source/audio_hash", "sha256:5f2c9a1e0b7d4c3a9e8f1d2b3c4a5e6f")
    add("sample_rate 999", "/source/sample_rate", 999)
    add("sample_rate 1000", "/source/sample_rate", 1000)
    add("sample_rate 768000", "/source/sample_rate", 768000)
    add("sample_rate 768001", "/source/sample_rate", 768001)
    add("sample_rate float integral", "/source/sample_rate", 44100.0)
    add("sample_rate fractional", "/source/sample_rate", 44100.5)
    add("channels 0", "/source/channels", 0)
    add("channels 9", "/source/channels", 9)
    add("frames 0", "/source/frames", 0)
    add("frames string", "/source/frames", "88200")
    add("frames bool", "/source/frames", True)
    # region
    add("region start = end", "/region/start_frame", 88200)
    add("region start negative", "/region/start_frame", -1)
    add("region end past source", "/region/end_frame", 88201)
    add("region trimmed", "/region/start_frame", 441)
    add("region reverse string", "/region/reverse", "true")
    add("region dc_remove absent", "/region/dc_remove", DELETE)
    add("region reverse missing", "/region/reverse", DELETE)
    # channels
    add("channel mode mid", "/channels/mode", "mid")
    add("channel mode bad", "/channels/mode", "stereo")
    add("polarity two", "/channels/invert_polarity", [True, False])
    add("polarity nine", "/channels/invert_polarity", [False] * 9)
    add("polarity number", "/channels/invert_polarity", [1])
    # pitch
    add("transpose 48", "/pitch/transpose_semitones", 48, B)
    add("transpose 49", "/pitch/transpose_semitones", 49, B)
    add("transpose fractional", "/pitch/transpose_semitones", 1.5, B)
    add("cents 100", "/pitch/fine_cents", 100, B)
    add("cents -100.5", "/pitch/fine_cents", -100.5, B)
    add("cents 12.5", "/pitch/fine_cents", 12.5, B)
    add("pitch mode shift", "/pitch/mode", "shift")
    add("pitch mode bad", "/pitch/mode", "stretch")
    add("target without root", "/pitch/target_note", 30, B)
    add("target mismatch", "/pitch/target_note", 31)
    add("root null target null", "/pitch", {"root_note": None, "target_note": None, "transpose_semitones": 0, "fine_cents": 0, "mode": "repitch"})
    add("root absent", "/pitch", {"transpose_semitones": 0, "fine_cents": 0.0, "mode": "repitch"})
    add("root midi 128", "/pitch/root_note", {"midi": 128, "source": "user"})
    add("root source bad", "/pitch/root_note", {"midi": 30, "source": "guess"})
    add("root extra", "/pitch/root_note", {"midi": 30, "source": "user", "confidence": 1})
    # time
    add("time ratio ok", "/time", {"mode": "ratio", "ratio": 2.0})
    add("time ratio 0.05", "/time", {"mode": "ratio", "ratio": 0.05})
    add("time ratio 20", "/time", {"mode": "ratio", "ratio": 20})
    add("time ratio missing", "/time", {"mode": "ratio"})
    add("time fit_frames", "/time", {"mode": "fit_frames", "target_frames": 44100, "algorithm": "transparent"})
    add("time fit_frames 0", "/time", {"mode": "fit_frames", "target_frames": 0})
    add("time bpm low", "/time/source_bpm", 19.5, B)
    add("time algorithm bad", "/time/algorithm", "elastique", B)
    add("akai cycle 19", "/time/akai/cycle_length", 19, B)
    add("akai freq 2050", "/time/akai/cycle_freq", 2050, B)
    add("akai unknown", "/time/akai/mode", 1, B)
    # effects
    for kind, params in (("filter", FILTER), ("eq", EQ), ("compressor", COMP), ("saturation", SAT), ("soft_clip", CLIP),
                         ("transient_shaper", TRANS), ("stereo_width", WIDTH), ("vintage_sampler", VINT)):
        add(f"fx {kind}", "/effects", [fx(kind, params)])
        add(f"fx {kind} label", "/effects", [fx(kind, params, label="Mine")])
        add(f"fx {kind} unknown param", "/effects", [fx(kind, dict(params, zzz=1))])
        add(f"fx {kind} unknown member", "/effects", [fx(kind, params, colour="red")])
        first = next(iter(params))
        add(f"fx {kind} missing {first}", "/effects", [fx(kind, {k: v for k, v in params.items() if k != first})])
    add("fx filter slope 30", "/effects", [fx("filter", dict(FILTER, slope_db_oct=30))])
    add("fx filter slope 12.0", "/effects", [fx("filter", dict(FILTER, slope_db_oct=12.0))])
    add("fx filter cutoff 9", "/effects", [fx("filter", dict(FILTER, cutoff_hz=9))])
    add("fx filter cutoff 30000", "/effects", [fx("filter", dict(FILTER, cutoff_hz=30000))])
    add("fx eq nine bands", "/effects", [fx("eq", {"bands": EQ["bands"] * 9})])
    add("fx eq linear", "/effects", [fx("eq", dict(EQ, phase="linear"))])
    add("fx eq q 0.04", "/effects", [fx("eq", {"bands": [dict(EQ["bands"][0], q=0.04)]})])
    add("fx comp detector rms", "/effects", [fx("compressor", dict(COMP, detector="rms", stereo_link=False, lookahead_ms=5))])
    add("fx comp ratio 0.5", "/effects", [fx("compressor", dict(COMP, ratio=0.5))])
    add("fx sat oversampling 3", "/effects", [fx("saturation", dict(SAT, oversampling=3))])
    add("fx sat model bad", "/effects", [fx("saturation", dict(SAT, model="valve"))])
    add("fx width 2.5", "/effects", [fx("stereo_width", {"width": 2.5})])
    add("fx width bass mono", "/effects", [fx("stereo_width", {"width": 1.0, "bass_mono_hz": 120})])
    add("fx vintage machine bad", "/effects", [fx("vintage_sampler", dict(VINT, machine="s3000"))])
    add("fx two distinct", "/effects", [fx("filter", FILTER), fx("soft_clip", CLIP, uid=UUID_B)])
    add("fx two same id", "/effects", [fx("filter", FILTER), fx("soft_clip", CLIP)])
    add("fx bypass number", "/effects", [dict(fx("filter", FILTER), bypass=0)])
    add("fx id not uuid", "/effects", [dict(fx("filter", FILTER), id="filter-1")])
    add("fx label 65 chars", "/effects", [fx("filter", FILTER, label="x" * 65)])
    add("fx label 64 non-ASCII", "/effects", [fx("filter", FILTER, label="é" * 64)])
    add("fx label 65 non-ASCII", "/effects", [fx("filter", FILTER, label="é" * 65)])
    add("fx label emoji and escapes", "/effects", [fx("filter", FILTER, label="Bass \"lo\" \\ ☃\U0001F3B9\t")])
    add("fx 33 stages", "/effects", [fx("stereo_width", WIDTH, uid=f"00000000-0000-4000-8000-{i:012x}") for i in range(33)])
    add("fx 32 stages", "/effects", [fx("stereo_width", WIDTH, uid=f"00000000-0000-4000-8000-{i:012x}") for i in range(32)])
    add("fx type unknown", "/effects", [dict(fx("filter", FILTER), type="chorus")])
    # loop
    add("loop enabled", "/loop", {"enabled": True, "start_frame": 22050, "end_frame": 66150, "mode": "forward", "crossfade_frames": 441, "crossfade_curve": "equal_power"})
    add("loop ping_pong", "/loop", {"enabled": True, "start_frame": 0, "end_frame": 88200, "mode": "ping_pong"})
    add("loop missing end", "/loop", {"enabled": True, "start_frame": 0})
    add("loop end past region", "/loop", {"enabled": True, "start_frame": 0, "end_frame": 88201})
    add("loop crossfade too long for pre-roll", "/loop", {"enabled": True, "start_frame": 100, "end_frame": 66150, "crossfade_frames": 101})
    add("loop crossfade too long for loop", "/loop", {"enabled": True, "start_frame": 40000, "end_frame": 40100, "crossfade_frames": 51})
    add("loop crossfade fits", "/loop", {"enabled": True, "start_frame": 40000, "end_frame": 40100, "crossfade_frames": 50})
    add("loop disabled with points", "/loop", {"enabled": False, "start_frame": 10, "end_frame": 5})
    add("loop mode bad", "/loop", {"enabled": False, "mode": "reverse"})
    # envelope
    add("fade curve s", "/envelope/fade_in", {"frames": 100, "curve": "s_curve"})
    add("fade curve log shape", "/envelope/fade_out", {"frames": 100, "curve": "logarithmic", "shape": -1})
    add("fade shape 1.5", "/envelope/fade_out", {"frames": 100, "curve": "exponential", "shape": 1.5})
    add("fade negative", "/envelope/fade_in", {"frames": -1, "curve": "linear"})
    add("fade curve bad", "/envelope/fade_in", {"frames": 1, "curve": "cosine"})
    add("fade missing curve", "/envelope/fade_in", {"frames": 1})
    add("amp ok", "/envelope/amp", {"attack_ms": 1, "hold_ms": 0, "decay_ms": 50.5, "sustain": 0.5, "release_ms": 100, "note_length_ms": 250})
    add("amp sustain 1.1", "/envelope/amp", {"attack_ms": 1, "hold_ms": 0, "decay_ms": 50, "sustain": 1.1, "release_ms": 100})
    add("amp absent", "/envelope/amp", DELETE)
    # level
    add("gain 48", "/level/gain_db", 48)
    add("gain -96.5", "/level/gain_db", -96.5)
    add("gain -6.02", "/level/gain_db", -6.02)
    add("gain 1e-05", "/level/gain_db", 1e-05)
    add("normalise peak", "/level/normalise", {"mode": "peak", "target": -0.3})
    add("normalise loudness", "/level/normalise", {"mode": "loudness", "target": -14, "ceiling_dbtp": -1})
    add("normalise target 0.1", "/level/normalise", {"mode": "peak", "target": 0.1})
    add("normalise mode bad", "/level/normalise", {"mode": "rms"})
    add("normalise ceiling -21", "/level/normalise", {"mode": "true_peak", "target": -1, "ceiling_dbtp": -21})
    return m


def main() -> int:
    DATA.mkdir(parents=True, exist_ok=True)
    meta = {"generator": "tests/streams/editor/tools/make_recipe_vectors.py",
            "python": sys.version.split()[0], "jsonschema": __import__("importlib.metadata").metadata.version("jsonschema")}

    nums = number_vectors()
    (DATA / "number_repr.json").write_text(json.dumps({"meta": meta, "vectors": nums}, indent=0) + "\n", encoding="utf-8")

    examples = []
    docs = {}
    for f in sorted((ROOT / "schema" / "examples").glob("*.json")):
        r = json.loads(f.read_text(encoding="utf-8"))
        docs[f.name] = r
        ok, why = verdict(r)
        assert ok, (f.name, why)
        c = canonical(r)
        examples.append({"file": f.name, "canonical": c, "sha256": hashlib.sha256(c.encode("utf-8")).hexdigest(),
                         "phase0_raw_sha256": phase0.recipe_hash(r),
                         "canonical_is_phase0_fixed_point": phase0.canonical_json(json.loads(c)).decode("utf-8") == c})
    for f in sorted((ROOT / "schema" / "examples" / "invalid").glob("*.json")):
        r = json.loads(f.read_text(encoding="utf-8"))
        ok, why = verdict(r)
        assert not ok, f.name
        examples.append({"file": "invalid/" + f.name, "valid": False, "reason": why})
    (DATA / "recipe_canonical.json").write_text(json.dumps({"meta": meta, "examples": examples}, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")

    corpus = []
    for name, base, path, value in mutations():
        doc = mutate(docs[base], path, value)
        ok, why = verdict(doc)
        entry = {"name": name, "text": json.dumps(doc, indent=(1 if len(corpus) % 10 == 0 else None), ensure_ascii=False), "valid": ok, "reason": why}
        if ok:
            c = canonical(doc)
            entry["canonical"] = c
            entry["sha256"] = hashlib.sha256(c.encode("utf-8")).hexdigest()
        corpus.append(entry)
    (DATA / "recipe_corpus.json").write_text(json.dumps({"meta": meta, "cases": corpus}, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    nvalid = sum(1 for c in corpus if c["valid"])
    print(f"number vectors: {len(nums)}; examples: {len(examples)}; corpus: {len(corpus)} ({nvalid} valid, {len(corpus) - nvalid} invalid)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
