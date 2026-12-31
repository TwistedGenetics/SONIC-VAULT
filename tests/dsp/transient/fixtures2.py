#!/usr/bin/env python3
"""The fresh sounds of SHAPER-CRITERIA-2 (D-77). Drawn once from one seed, the commit of Review 14; committed before any stage was run on them.
    fixtures2.py            checks that this machine makes the bytes of fixtures2.json (exit 1 when not)
    fixtures2.py --write    writes fixtures2.json: the drawn settings and the SHA-256 of each sound (interleaved float32, little-endian)"""
import hashlib, json, os, sys
import numpy as np
SEED = 0xD46A76C4; HERE = os.path.dirname(os.path.abspath(__file__)); f32 = np.float32
EDGE = f32(2.0 ** -126); BELOW = np.nextafter(EDGE, f32(0)); ABOVE = np.nextafter(EDGE, f32(1)); LEAST = f32(2.0 ** -149)
BORDER = np.array([EDGE, BELOW, ABOVE, LEAST, 2 * LEAST, 2.0 ** -127, 2.0 ** -125, np.nextafter(f32(2.0 ** -125), f32(0)), 2.0 ** -124, 2.0 ** -124 * 1.0001, 2.0 ** -123, 2.0 ** -120, 0], f32)

def make():
    """name -> (rate, channels x frames in float32). The kind is the name without its number."""
    rng = np.random.default_rng(SEED); out = {}
    u = lambda a, b: float(rng.uniform(a, b)); lg = lambda a, b: float(np.exp(rng.uniform(np.log(a), np.log(b)))); pick = lambda v: v[int(rng.integers(len(v)))]
    def put(name, fs, x): out[name] = (fs, np.atleast_2d(x).astype(f32))
    def hit(fs, n, at, tone=None, decay=None, level=None):
        t = (np.arange(n) - at) / fs; on = t >= 0; t = np.where(on, t, 0); return on * (level or lg(.1, 1)) * np.minimum(1, t * 1000 / lg(.05, 2)) * np.exp(-t * 1000 / (decay or lg(8, 150))) * np.sin(2 * np.pi * (tone or lg(50, 9000)) * t + u(0, 6.28))
    def loud(fs, n, every=(.08, .2)):                                  # hits of 3 to 8 ms, then nothing
        x = np.zeros(n); at = int(.02 * fs); on = np.zeros(n, bool)
        while at < n - fs // 100: m = int(u(.003, .008) * fs); x[at:at + m] = u(.3, 1) * np.sign(rng.normal(size=m)); on[at:at + m] = True; at += int(u(*every) * fs)
        return x.astype(f32), on
    sign = lambda n: np.where(rng.uniform(size=n) < .5, f32(-1), f32(1))
    for i in range(8):                                                 # decays into tiny values: at the end, and again under the next hit
        fs = pick((44100, 48000, 96000)); n = int(.9 * fs); at = int(u(0, .1) * fs); d = lg(1, 5); x = hit(fs, n, at, decay=d) + (hit(fs, n, at + int(u(.3, .5) * fs), decay=d) if i % 2 else 0); put(f"dying hit {i + 1}", fs, x if i % 3 else np.array([x, u(.1, .9) * x]))
    for i in range(8):                                                 # a bed of sizes from 2^-149 to 2^-118 between loud hits, both signs, with zeros
        fs = pick((44100, 48000, 96000)); n = fs; x, on = loud(fs, n); bed = (np.exp2(rng.uniform(-149, -118, n)).astype(f32) * sign(n)); bed[rng.uniform(size=n) < .02] = f32(-0.0); bed[rng.uniform(size=n) < .02] = f32(0); put(f"tiny bed {i + 1}", fs, np.where(on, x, bed))
    for i in range(6):                                                 # the exact borders beside loud hits in the other channel, and the other way round
        fs = pick((44100, 48000)); n = fs; x, on = loud(fs, n); b = BORDER[rng.integers(len(BORDER), size=(2, n))] * np.array([sign(n), sign(n)]); put(f"border {i + 1}", fs, np.array([np.where(on, x, b[0]), b[1]]))
    for i in range(4):                                                 # never over -60 dBFS: nothing at all may change
        fs = pick((44100, 96000)); n = fs // 2; v = np.exp2(rng.uniform(-149, -10, n)).astype(f32) * sign(n); v[::11] = f32(-0.0); v[5::13] = BORDER[rng.integers(len(BORDER), size=len(v[5::13]))]; put(f"quiet everywhere {i + 1}", fs, np.clip(v, f32(-.00099), f32(.00099)))
    for i in range(6):                                                 # breaks over a bass, 160 to 176 BPM; every second one rounded to 16 or 24 bits
        fs = pick((44100, 48000)); n = int(1.5 * fs); t = np.arange(n) / fs; x = u(.1, .4) * np.sin(2 * np.pi * lg(35, 90) * t + u(0, 6)); step = 60 / u(160, 176) / 4
        for k in range(int(1.4 / step)):
            if rng.uniform() < .7: x = x + hit(fs, n, int(k * step * fs))
        x = x / np.abs(x).max() * u(.5, 1); q = 2.0 ** pick((15, 23)); put(f"break {i + 1}", fs, np.round(x * q) / q if i % 2 else np.array([x, -x]) if i == 2 else x)
    for i in range(4):                                                 # float files far over full scale
        fs = 44100; n = fs; x = sum(hit(fs, n, int(u(0, .8) * fs)) for _ in range(6)); put(f"over full scale {i + 1}", fs, x / np.abs(x).max() * lg(1.5, 8))
    for i in range(4):                                                 # an 808: a falling tone down to 25 to 45 Hz
        fs = pick((44100, 48000)); n = int(1.5 * fs); t = np.arange(n) / fs; low = u(25, 45); put(f"falling bass {i + 1}", fs, u(.5, 1) * np.exp(-t / u(.3, 1)) * np.sin(2 * np.pi * (low * t + u(100, 300) * .03 * (1 - np.exp(-t / .03)))))
    for n in (1, 2, 44, 45, 200): put(f"short tiny {n}", 44100, BORDER[rng.integers(len(BORDER), size=n)] * sign(n)); x = u(.5, 1) * sign(n); x[n // 2:] = f32(2.0 ** -126); put(f"short loud {n}", 44100, x)
    for i, fs in enumerate((8000, 192000)): n = fs // 2; x, on = loud(fs, n); put(f"other rate {i + 1}", fs, np.where(on, x, BORDER[rng.integers(len(BORDER), size=n)] * sign(n)))
    z = np.zeros(44100, f32); put("zeros 1", 44100, -z); w = np.where(np.arange(44100) % 3 == 0, f32(-0.0), f32(0)); w[1000:1200] = .8; put("zeros 2", 44100, w)
    return out
def kind(name): return name.rsplit(" ", 1)[0]
def settings():
    """name -> six drawn (attack, sustain, speed), as the app's controls can set them: 0.1 dB and 1 %."""
    rng = np.random.default_rng([SEED, 1]); return {k: [(round(float(rng.uniform(-12, 12)), 1), round(float(rng.uniform(-12, 12)), 1), round(float(rng.uniform(0, 1)), 2)) for _ in range(6)] for k in make()}
def digest(x): return hashlib.sha256(np.ascontiguousarray(x.T, "<f4").tobytes()).hexdigest()

if __name__ == "__main__":
    s = settings(); made = {k: dict(rate=fs, channels=len(x), frames=x.shape[1], sha256=digest(x), settings=[list(v) for v in s[k]]) for k, (fs, x) in make().items()}; path = os.path.join(HERE, "fixtures2.json")
    if "--write" in sys.argv:
        with open(path, "w") as f: json.dump(dict(seed=SEED, sounds=made), f, separators=(",", ":")); f.write("\n")
    held = json.load(open(path))["sounds"]; wrong = [k for k in made if held.get(k) != made[k]]
    print(f"{len(made)} sounds, {len(wrong)} not as committed", *wrong[:5]); sys.exit(bool(wrong) or len(held) != len(made))
