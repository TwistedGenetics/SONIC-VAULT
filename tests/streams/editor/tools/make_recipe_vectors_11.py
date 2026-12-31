#!/usr/bin/env python3
"""Independent reference vectors for recipe schema 1.1 (ADR-0041), beside make_recipe_vectors.py: canonical text and SHA-256
of the examples in schema/examples/v1_1, and mutations of them with the verdict of jsonschema plus the semantic rules of
tools/phase0/check_schemas.py, and the verdict of the kept 1.0 schema. Nothing comes from the C++ code.
Writes tests/streams/editor/data/recipe_v11.json."""
import hashlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_recipe_vectors import DATA, DELETE, ROOT, Draft202012Validator, canonical, mutate, verdict  # noqa: E402

V11 = ROOT / "schema" / "examples" / "v1_1"
OLD = Draft202012Validator(json.loads((V11 / "schema-1.0" / "recipe.schema.json").read_text(encoding="utf-8")))


def main() -> int:
    cases = []

    def add(name, doc):
        ok, why = verdict(doc)
        e = {"name": name, "text": json.dumps(doc), "valid": ok, "reason": why, "valid10": not any(OLD.iter_errors(doc))}
        if ok:
            e["canonical"] = canonical(doc)
            e["sha256"] = hashlib.sha256(e["canonical"].encode()).hexdigest()
        cases.append(e)

    a = json.loads((V11 / "break_think_136_to_170_slices.json").read_text(encoding="utf-8"))
    b = json.loads((V11 / "break_think_cropped_slower_repeat.json").read_text(encoding="utf-8"))
    c = json.loads((V11 / "break_think_cropped_slower_gap_2.json").read_text(encoding="utf-8"))
    plain = json.loads((ROOT / "schema" / "examples" / "reese_fsharp.json").read_text(encoding="utf-8"))
    add("example gap", a)
    add("example repeat, cropped", b)
    add("example gap by method 2, cropped", c)
    m = lambda name, path, value, base=a: add(name, mutate(base, path, value))
    m("version 1.0.0 with slices", "/schema_version", "1.0.0")
    m("version 1.0.9 with slices", "/schema_version", "1.0.9")
    m("version 1.2.0 with slices", "/schema_version", "1.2.0")
    m("version 1.1.0 with nothing new", "/schema_version", "1.1.0", plain)
    m("version 1.1.3 with nothing new", "/schema_version", "1.1.3", plain)
    m("no points", "/time/slice_points", DELETE)
    m("empty points", "/time/slice_points", [])
    m("one point", "/time/slice_points", [0])
    m("two points", "/time/slice_points", [0, 1])
    m("points equal", "/time/slice_points", [0, 100, 100, 200])
    m("points not in order", "/time/slice_points", [0, 200, 100])
    m("first point not the region start", "/time/slice_points", [1, 200])
    m("last point is the region end", "/time/slice_points", [0, 155647])
    m("last point before the region end", "/time/slice_points", [0, 155646])
    m("negative point", "/time/slice_points", [-1, 200])
    m("fractional point", "/time/slice_points", [0, 200.5])
    m("integral float point", "/time/slice_points", [0, 200.0])
    m("point as text", "/time/slice_points", [0, "200"])
    m("points not a list", "/time/slice_points", 200)
    m("4096 points", "/time/slice_points", [i * 30 for i in range(4096)])
    m("4097 points", "/time/slice_points", [i * 30 for i in range(4097)])
    m("no tail", "/time/tail", DELETE)
    m("tail repeat", "/time/tail", "repeat")
    m("tail unknown", "/time/tail", "loop")
    m("no algorithm but points", "/time/algorithm", DELETE)
    m("akai with points", "/time/algorithm", "akai_classic")
    m("no stretcher", "/engine/algorithms/stretcher", DELETE)
    m("other stretcher", "/engine/algorithms/stretcher", "tg.slicefit/3")
    m("method 2, tail gap", "/engine/algorithms/stretcher", "tg.slicefit/2")       # Review 11: a recipe value of its own
    m("method 2, tail repeat", "/engine/algorithms/stretcher", "tg.slicefit/2", b)  # research only: no recipe value
    m("method 2, tail repeat by the tail", "/time/tail", "repeat", c)
    m("method 2.0", "/engine/algorithms/stretcher", "tg.slicefit/2.0")
    m("method 2 without a tail", "/time/tail", DELETE, c)
    m("method 2 in a 1.0 recipe", "/schema_version", "1.0.0", c)
    m("mode none", "/time/mode", "none")
    m("mode fit_frames", "/time", {"mode": "fit_frames", "target_frames": 9, "algorithm": "slices", "slice_points": [0, 9], "tail": "gap"})
    m("akai parameters", "/time/akai", {})
    m("transient_preserve", "/time/transient_preserve", True)
    m("target_frames", "/time/target_frames", 100)
    m("ratio beside tempos", "/time/ratio", 0.8)
    m("tempos beside ratio", "/time/source_bpm", 136.0, b)
    m("crop moved", "/region/start_frame", 999, b)
    m("crop ends before a point", "/region/end_frame", 40001, b)
    m("crop ends after the last point", "/region/end_frame", 40002, b)
    m("tail in a 1.0 recipe", "/time", {"mode": "none", "tail": "gap"}, plain)
    m("points in a 1.0 recipe", "/time", {"mode": "none", "slice_points": [0, 5]}, plain)
    m("unknown member", "/time/slices", 1)
    (DATA / "recipe_v11.json").write_text(json.dumps({"cases": cases}, indent=1) + "\n", encoding="utf-8")
    valid = [c for c in cases if c["valid"]]
    print(len(cases), "cases,", len(valid), "valid; valid ones the 1.0 schema accepts too:", [c["name"] for c in valid if c["valid10"]])
    for c in cases: print("ok " if c["valid"] else "no ", c["name"], "|", c["reason"][:110])
    return 0


if __name__ == "__main__":
    sys.exit(main())
