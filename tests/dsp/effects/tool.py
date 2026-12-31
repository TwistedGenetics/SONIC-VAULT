"""Runs the product's render (sv_effect_tool, sources through renderAudio) for the measurements of the filter and the transient shaper."""
import importlib.util, os, subprocess, tempfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
def load(name, *parts):
    s = importlib.util.spec_from_file_location(name, os.path.join(HERE, *parts)); m = importlib.util.module_from_spec(s); s.loader.exec_module(m); return m

class Refused(Exception): pass
class Tool:
    """One process; a job is a line, the answer a line. Sounds go through files in a private folder: float32 in, float64 out, planar."""
    def __init__(self, exe):
        self.dir = tempfile.TemporaryDirectory(); self.p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); self.a = os.path.join(self.dir.name, "in"); self.b = os.path.join(self.dir.name, "out")
    def ask(self, line):
        self.p.stdin.write(line + "\n"); self.p.stdin.flush(); r = self.p.stdout.readline().strip()
        if not r: raise RuntimeError("the tool stopped at: " + line)
        if r.startswith("refused"): raise Refused(r[8:])
        return r.split()[1:]
    def render(self, effect, x, fs, encode=False):
        """effect: 'filter <shape> <fc> <r> <slope>' or 'transient <A> <S> <speed or ->', several joined by ' + '. x: channels x frames, or one channel.
        Returns the result, and with encode the encoder's (clipped at 16 bit, clipped at 24 bit, over in float)."""
        x = np.atleast_2d(np.asarray(x, np.float32)); x.tofile(self.a); r = self.ask(f"render {fs} {len(x)} {int(encode)} {self.a} {self.b} {effect}")
        y = np.fromfile(self.b).reshape(len(x), -1); return (y, [int(v) for v in r]) if encode else y
    def exported(self, effect, x, fs):
        """The result as render() gives it, and the samples of the 32-bit float WAV the product writes from it (read here without the product)."""
        x = np.atleast_2d(np.asarray(x, np.float32)); x.tofile(self.a); w = self.b + ".wav"; self.ask(f"export {fs} {len(x)} {self.a} {self.b} {w} {effect}"); b = open(w, "rb").read(); at = 12
        if b[:4] != b"RIFF" or b[20:22] != b"\x03\x00": raise RuntimeError("not a float WAV")
        while b[at:at + 4] != b"data": at += 8 + int.from_bytes(b[at + 4:at + 8], "little")
        n = int.from_bytes(b[at + 4:at + 8], "little"); return np.fromfile(self.b).reshape(len(x), -1), np.frombuffer(b[at + 8:at + 8 + n], "<f4").reshape(-1, len(x)).T.copy()

class Table:
    def __init__(self): self.failed = []
    def verdict(self, name, ok, text): print(f"{name:12} {'PASS' if ok else 'FAIL'}  {text}", flush=True); self.failed += [] if ok else [name]
    def report(self, name, text): print(f"{name:12} ----  {text}", flush=True)
def filt(shape, fc, r, slope): return f"filter {shape} {float(fc)!r} {float(r)!r} {slope}"
def shaper(a, s, p=0.5): return f"transient {float(a)!r} {float(s)!r} {'-' if p is None else repr(float(p))}"
