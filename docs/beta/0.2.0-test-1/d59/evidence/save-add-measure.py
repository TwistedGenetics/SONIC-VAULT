# NumPy only; shares no code with Sonic Vault. Reads the exported packs and measures length, pitch, level, loop and root.
import sys, wave, struct, numpy as np
from pathlib import Path
root = Path(sys.argv[1]); speed = 2 ** (3/12); bar = 60000; tones = [720, 830]
def chunks(b):
    at = 12
    while at + 8 <= len(b):
        n = struct.unpack('<I', b[at+4:at+8])[0]; yield b[at:at+4], b[at+8:at+8+n]; at += 8 + n + (n & 1)
for ch in (1, 2):
    f = next((root / f'pack-{ch}ch').rglob('Next Track Break 2 Bars.wav')); raw = f.read_bytes()
    with wave.open(str(f)) as w: p, n, c, width = w.getparams(), w.getnframes(), w.getnchannels(), w.getsampwidth(); data = w.readframes(n)
    a = np.frombuffer(data, dtype=np.uint8).reshape(-1, width).astype(np.int64)
    v = sum(a[:, i] << (8*i) for i in range(width)); v = np.where(v >= 1 << (8*width-1), v - (1 << (8*width)), v) / float(1 << (8*width-1)); x = v.reshape(-1, c)
    print(f'{ch} ch: {n} frames (expected {round(2*bar/speed)}), {p.framerate} Hz, {8*width} bit')
    for k in range(c):
        for h in range(2):
            s = x[h*(n//2)+2000:(h+1)*(n//2)-2000, k]; win = np.hanning(len(s)); N = 1 << 21
            m = np.abs(np.fft.rfft(s*win, N)); fr = np.fft.rfftfreq(N, 1/p.framerate); ok = (fr > 400) & (fr < 1800); i = np.argmax(np.where(ok, m, 0))
            want = tones[h] * (1.5 if k else 1) * speed
            print(f'  channel {k+1} bar {h+1}: {fr[i]:.3f} Hz (expected {want:.3f}, {1200*np.log2(fr[i]/want):+.3f} cent), {20*np.log10(2*m[i]/win.sum()/0.15):+.3f} dB (expected -3.000)')
    smpl = dict(chunks(raw)).get(b'smpl'); print('  root', struct.unpack('<I', smpl[12:16])[0], 'loop', struct.unpack('<II', smpl[44:52]), f'(expected 51, 0 to {n-1})')
