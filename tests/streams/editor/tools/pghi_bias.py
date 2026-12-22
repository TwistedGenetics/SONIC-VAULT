"""(H2) of S5-EVALUATION-PLAN.md section 10.1: the frequency tg.eval.pghi/1 should give a stationary sine.

For the largest bin m of a Hann-windowed frame (M = 2048, gamma = 0.25645 M^2), the preregistered method advances
the phase by 2 pi m / M + (M / gamma) (s(m+1) - s(m-1)) / 2 per sample, s = log |c|. This script computes that
value from NumPy's FFT (no code shared with the stretcher), as the mean over 64 frame phases, and prints the
offset in cents beside the measured one. Usage: pghi_bias.py
"""
import math
import numpy as np

M = 2048
GAMMA = 0.25645 * M * M
CASES = [(440.0, 44100, -0.739), (440.0, 48000, 1.186), (1000.0, 44100, -0.303)]


def predicted_cents(f, fs):
    l = np.arange(-M // 2, M // 2)
    win = 0.5 + 0.5 * np.cos(2 * np.pi * l / M)
    vals = []
    for k in range(64):
        phi = 2 * np.pi * k / 64
        frame = np.sin(2 * np.pi * f * l / fs + phi) * win
        mag = np.abs(np.fft.rfft(np.roll(frame, M // 2)))
        m = int(np.argmax(mag))
        s = np.log(mag)
        omega = 2 * np.pi * m / M + (M / GAMMA) * (s[m + 1] - s[m - 1]) / 2
        vals.append(1200 * math.log2(omega * fs / (2 * np.pi) / f))
    return float(np.mean(vals)), float(np.min(vals)), float(np.max(vals))


def main():
    worst = 0.0
    for f, fs, measured in CASES:
        mean, lo, hi = predicted_cents(f, fs)
        worst = max(worst, abs(mean - measured))
        print(f"{f:g} Hz at {fs} Hz: predicted {mean:+.3f} cents (over frame phases {lo:+.3f} to {hi:+.3f}); measured {measured:+.3f}; difference {mean - measured:+.3f}")
    print(f"largest difference between prediction and measurement {worst:.3f} cents (target 0.05); NumPy {np.__version__}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
