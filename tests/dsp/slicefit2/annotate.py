"""The annotation of a break: where its hits begin, tg.eval.annotate/1. Independent of the generator's time table (it looks at the audio of each sound ALONE), of every onset detector and of the method under test.

A sound begins at its first frame that reaches 1/1000 (-60 dB) of its own peak. Two beginnings less than 30 ms apart are one hit, at the earlier one (as in the older sets). Every sound counts, however quiet:
nothing is left out because it could be hard to hear."""
import numpy as np

METHOD, BEGIN_DB, MERGE = "tg.eval.annotate/1", -60.0, 0.030


def annotate(stems, rate: int) -> list[int]:
    begins = []
    for at, v, _ in stems:
        a = np.abs(v)
        begins.append(int(at + np.argmax(a >= a.max() * 10 ** (BEGIN_DB / 20))))
    hits: list[int] = []
    for b in sorted(begins):
        if not hits or b - hits[-1] >= MERGE * rate: hits.append(b)
    return hits
