#!/usr/bin/env python3
"""The separate sounds Review 09 asks for (section 5, D2), used for the filter and the transient shaper. Written and committed BEFORE the product code.
Every free number (tone, phase, rise, level, spacing, length) is drawn from one fixed seed, the commit of Review 09, and nothing was drawn twice or
chosen by its result: no stage was run on these sounds before this file was committed.
    fixtures.py            checks that this machine makes the bytes of fixtures.json (exit 1 when not)
    fixtures.py --write    writes fixtures.json: the drawn numbers and the SHA-256 of each sound (interleaved float32, little-endian)"""
import hashlib, json, os, sys
import numpy as np

SEED = 0x7CF92E5C
HERE = os.path.dirname(os.path.abspath(__file__))

def hit(fs, frames, at, tone, decay_ms, rise_ms, level, phase):
    """A decaying tone from frame `at` on; a straight rise, then exponential."""
    t = (np.arange(frames) - at) / fs; on = t >= 0; t = np.where(on, t, 0)
    return on * level * np.minimum(1, t * 1000 / rise_ms if rise_ms > 0 else 1) * np.exp(-t * 1000 / decay_ms) * np.sin(2 * np.pi * tone * t + phase)

def make():
    """name -> (rate, channels x frames in float32, what was drawn, the frames where hits begin)"""
    rng = np.random.default_rng(SEED); out = {}
    u = lambda a, b: float(rng.uniform(a, b)); lg = lambda a, b: float(np.exp(rng.uniform(np.log(a), np.log(b)))); pick = lambda v: v[int(rng.integers(len(v)))]
    def put(name, fs, x, drawn, onsets=()):
        x = np.atleast_2d(np.asarray(x, np.float64)); p = np.abs(x).max()
        if p > 1: x = x / p                                       # full scale is the most a source of this kind has
        out[name] = (fs, x.astype(np.float32), drawn, [int(v) for v in onsets])
    def random_hit(fs, frames, at, low=50, high=9000, decay=(8, 200)):
        d = dict(tone=lg(low, high), decay_ms=lg(*decay), rise_ms=lg(.05, 5), level=lg(.05, 1), phase=u(0, 2 * np.pi)); return hit(fs, frames, at, **d), d
    # dense hits: 40 at uneven distances of 25 to 110 ms, over each other
    for i in range(3):
        fs = (44100, 48000, 96000)[i]; at = np.cumsum([u(.025, .110) for _ in range(40)]); n = int((at[-1] + .4) * fs); x = np.zeros(n); d = []
        for a in at: h, q = random_hit(fs, n, int(a * fs)); x += h; d.append(q)
        put(f"dense hits {i + 1}", fs, x, d, at * fs)
    # a break over a held bass, stereo: hits panned, bass in the middle
    for i in range(3):
        fs = 44100; n = 3 * fs; t = np.arange(n) / fs; b = dict(tone=lg(35, 110), level=u(.15, .5), second=u(0, .5), phase=u(0, 2 * np.pi)); step = 60 / u(150, 180) / 4
        bass = b["level"] * (np.sin(2 * np.pi * b["tone"] * t + b["phase"]) + b["second"] * np.sin(4 * np.pi * b["tone"] * t)); x = np.array([bass, bass]); at = []; d = [b, dict(step_s=step)]
        for k in range(int(2.8 / step)):
            if rng.uniform() < .35: continue
            a = int(k * step * fs); pan = u(.2, .8); h, q = random_hit(fs, n, a); x += np.array([1 - pan, pan])[:, None] * 2 * h; at.append(a); d.append(q | dict(pan=pan))
        put(f"bass and break {i + 1}", fs, x, d, at)
    # the second channel is exactly the first turned over
    for i in range(2):
        fs = pick((44100, 48000)); n = 2 * fs; x = .1 * rng.normal(size=n) * np.exp(-((np.arange(n) / fs * u(3, 9)) % 1) * u(3, 9)); at = sorted(int(u(0, 1.6) * fs) for _ in range(6)); d = []
        for a in at: h, q = random_hit(fs, n, a); x = x + h; d.append(q)
        put(f"opposed channels {i + 1}", fs, np.array([x, -x]), d, at)
    # one hit, then a quiet sound that goes on: above, at and under the floor of -60 dBFS
    for i, db in enumerate((-45, -60, -75)):
        fs = 44100; n = 4 * fs; a = int(u(.5, 1) * fs); h, q = random_hit(fs, n, a, decay=(10, 60)); h *= .9 / q["level"]; v = 10 ** (db / 20); t = np.arange(n) / fs; f = lg(80, 4000)
        put(f"quiet tail {-db}", fs, h + v * .7 * np.sin(2 * np.pi * f * t + u(0, 6)) + v * .3 * rng.uniform(-1, 1, n), [q | dict(level=.9), dict(tail_dbfs=db, tail_tone=f)], [a])
    # hits one frame before, on and after the edges of blocks
    for size in (64, 128, 512, 1000):
        fs = 44100; n = 60 * 1000; at = [int(k * size + o) for k, o in zip(sorted(set(int(v) for v in rng.integers(1, n // size - 4, 9))), (-1, 0, 1) * 3)]; x = np.zeros(n); d = []
        for a in at: h, q = random_hit(fs, n, a, decay=(5, 40)); x += h; d.append(q)
        put(f"block edges {size}", fs, x, d, at)
    # low and very low tones, held, with their own start
    for i in range(6):
        fs = pick((44100, 48000, 96000)); f = lg(8, 45); n = 3 * fs; v = lg(.05, 1); ph = u(0, 2 * np.pi); r = lg(.1, 60); t = np.arange(n) / fs
        put(f"low tone {i + 1}", fs, v * np.minimum(1, t * 1000 / r) * np.sin(2 * np.pi * f * t + ph), [dict(tone=f, level=v, phase=ph, rise_ms=r)], [0])
    # single hits: every kind of phase, rise, decay and level
    for i in range(24):
        fs = pick((44100, 48000, 96000)); n = int(.8 * fs); a = int(u(0, .2) * fs); h, q = random_hit(fs, n, a, 40, 12000, (4, 250)); put(f"single hit {i + 1}", fs, h, [q], [a])
    # very short slices, cut from the middle of noise and of a tone
    for n in (1, 2, 3, 10, 43, 44, 45, 100, 441):
        f = lg(50, 5000); x = u(.2, 1) * np.sin(2 * np.pi * f * np.arange(n) / 44100 + u(0, 6)) + .1 * rng.uniform(-1, 1, n); put(f"slice of {n}", 44100, x, [dict(tone=f)], [0])
    # near full scale: loud noise and a clipped-looking wave, both reaching exactly 1
    for i in range(2):
        fs = pick((44100, 48000)); n = 2 * fs; f = lg(40, 2000); x = rng.normal(size=n) if i == 0 else np.clip(u(2, 8) * np.sin(2 * np.pi * f * np.arange(n) / fs + u(0, 6)), -1, 1)
        put(f"full scale {i + 1}", fs, x / np.abs(x).max(), [dict(kind=("noise", "clipped tone")[i], tone=f)], [0])
    return out

SHAPES = ("lowpass", "highpass", "bandpass", "notch")
def filter_settings(sounds):
    """Four settings of the filter for each sound: name -> [(shape, cutoff_hz, resonance, slope)]."""
    rng = np.random.default_rng([SEED, 1])
    return {k: [(SHAPES[int(rng.integers(4))], float(np.exp(rng.uniform(np.log(20), np.log(min(30000, .45 * fs))))), float(rng.uniform(0, 1)), (12, 24)[int(rng.integers(2))]) for _ in range(4)] for k, (fs, *_) in sounds.items()}
def filter_tones():
    """The 24 steady tones of F1: (rate, shape, cutoff_hz, resonance, slope, tone)."""
    rng = np.random.default_rng([SEED, 2]); out = []
    for _ in range(24):
        fs = (8000, 44100, 48000, 96000, 192000)[int(rng.integers(5))]; fc = float(np.exp(rng.uniform(np.log(20), np.log(min(30000, .45 * fs)))))
        out.append((fs, SHAPES[int(rng.integers(4))], fc, float(rng.uniform(0, 1)), (12, 24)[int(rng.integers(2))], float(np.exp(rng.uniform(np.log(20), np.log(.4 * fs))))))
    return out

def digest(x): return hashlib.sha256(np.ascontiguousarray(x.T, "<f4").tobytes()).hexdigest()

if __name__ == "__main__":
    sounds = make(); settings = filter_settings(sounds)
    made = {k: dict(rate=fs, channels=len(x), frames=x.shape[1], sha256=digest(x), onsets=on, filter=[list(v) for v in settings[k]], drawn=d) for k, (fs, x, d, on) in sounds.items()}; path = os.path.join(HERE, "fixtures.json")
    if "--write" in sys.argv:
        with open(path, "w") as f: json.dump(dict(seed=SEED, filter_tones=[list(v) for v in filter_tones()], sounds=made), f, separators=(',', ':')); f.write("\n")
    held = json.load(open(path))["sounds"]; wrong = [k for k in made if any(held.get(k, {}).get(f) != made[k][f] for f in ("sha256", "filter"))]
    print(f"{len(made)} sounds, {len(wrong)} not as committed", *wrong[:5]); sys.exit(bool(wrong) or len(held) != len(made))
