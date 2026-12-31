"""Compares what source_runs printed and wrote in several builds (D-73). sources.py BASE=DIR NAME=DIR...     DIR holds out.txt and the samples.
Measures only: no limit, no verdict. Levels are dB of full scale."""
import os, sys
import numpy as np

def read(d): return {tuple(l.split(" ")[:2]): l.rstrip("\n").split(" ", 2)[2] for l in open(os.path.join(d, "out.txt"))}
if __name__ == "__main__":
    builds = [a.split("=", 1) for a in sys.argv[1:]]; base, where = builds[0]; b = read(where)
    print(f"{len({k[0] for k in b})} files; compared with {base}\n| file | stage | " + " | ".join(n for n, _ in builds[1:]) + " |\n|---|---|" + "---|" * (len(builds) - 1))
    for (f, stage), value in b.items():
        cells = []
        for n, d in builds[1:]:
            other = read(d).get((f, stage))
            if other == value: cells.append("equal"); continue
            if stage in ("joins", "score"):
                x, y = value.split(","), (other or "").split(",")
                cells.append(f"{sum(p != q for p, q in zip(x, y)) + abs(len(x) - len(y))} of {len(x)} differ" if stage == "joins" else f"{other} for {value}"); continue
            x, y = (np.fromfile(os.path.join(p, f"{f}.{stage}")) for p in (where, d))
            cells.append(f"{len(x)} and {len(y)} samples" if len(x) != len(y) else f"{20 * np.log10(np.abs(x - y).max()):.1f} dB")
        print(f"| {f} | {stage} | " + " | ".join(cells) + " |")
