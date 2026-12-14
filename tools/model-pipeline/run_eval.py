"""D-13 evaluation run (developer tool; local only, no network).

    python tools/model-pipeline/run_eval.py --refset refset.json --audio-root /path/to/reference/audio \\
        --model-dir "<Models>/<name>/<version>" [--provider CoreMLExecutionProvider] --out report-dir
    python tools/model-pipeline/run_eval.py --refset refset.json --audio-root DIR --dummy --out report-dir

The model folder is verified against its manifest before loading. The audio is opened read-only. The report
names items by opaque id only. Needs onnxruntime for --model-dir (not pinned until the registers accept it).
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from svpipe import adapters, protocol, refset  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--refset", required=True)
    ap.add_argument("--audio-root", required=True)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--model-dir")
    g.add_argument("--dummy", action="store_true", help="the deterministic test adapter (no model)")
    ap.add_argument("--provider", default="CPUExecutionProvider")
    ap.add_argument("--label-key", default="category")
    ap.add_argument("--similar-pairs", help="JSON list of [id, id] pairs judged similar by the owner")
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    rs = refset.load(a.refset)
    adapter = adapters.DummyAdapter() if a.dummy else adapters.OnnxAdapter(a.model_dir, a.provider)
    pairs = None
    if a.similar_pairs:
        ids = {it.id: i for i, it in enumerate(rs.items)}
        pairs = [(ids[x], ids[y]) for x, y in json.load(open(a.similar_pairs))]
    report = protocol.run(rs, a.audio_root, adapter, a.label_key, a.seed, pairs)
    protocol.write(report, a.out)
    print(json.dumps({k: {"top1": v["top1"], "macro_f1": v["macro_f1"], "ece": v["ece"]} for k, v in report["conditions"].items()}, indent=1))


if __name__ == "__main__":
    main()
