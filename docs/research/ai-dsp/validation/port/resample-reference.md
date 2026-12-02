# Reference measurements for the two revised resampling bounds

Commit `ae59c17`; Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1; Linux-6.18.44-fc-v1098-x86_64-with-glibc2.39.

Command: `python prototypes/ai-dsp/reference_bounds.py --cli build/local/tests/sv_ai_dsp_cli --out DIR`.

Bounds in `tests/streams/ai-dsp/test_ml_dsp.cpp` (provisional numerical tolerances, Review 02): DC within -80 dB (first written as exact); 1,050 Hz gain within ±0.02 dB (first written as ±0.01 dB); 16 kHz below -40 dB (unchanged).

| Rate | Quantity | Bound | SciPy `resample_poly` (reference) | Filter design (reference) | C++ port (under test) |
|---|---|---|---|---|---|
| 44100 | DC deviation (dB re 0.25) | ≤ -80 | -313.1 | worst branch DC gain exact | -313.1 |
| 44100 | 1,050 Hz gain (dB) | ±0.02 | +0.0090 | response +0.0090 | +0.0090 |
| 44100 | 16 kHz gain (dB) | < -40 | -64.7 | - | -64.7 |
| 48000 | DC deviation (dB re 0.25) | ≤ -80 | -90.1 | worst branch DC gain -90.1 | -90.1 |
| 48000 | 1,050 Hz gain (dB) | ±0.02 | +0.0118 | response +0.0118 | +0.0118 |
| 48000 | 16 kHz gain (dB) | < -40 | -63.8 | - | -63.8 |

The design's passband ripple from 0 to 9,000 Hz: 44100 Hz -0.0073 to +0.0212 dB; 48000 Hz -0.0059 to +0.0212 dB. The ±0.02 dB bound holds at 1,050 Hz, the test's frequency, not across the whole passband.

The filter has 41 taps at 44100 Hz (up 1, down 2), 6401 taps at 48000 Hz (up 147, down 320).
Synthetic test signals; these numbers describe the resampler's numerical behaviour, nothing about music.
