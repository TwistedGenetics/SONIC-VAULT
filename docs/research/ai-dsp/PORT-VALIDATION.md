# Validation of the C++ ports: tempo, key and octave check (second increment)

**What was ported.** The Python reference methods `tempo/0.2.0-proto`, `key/0.2.0-proto` and `octave-check/0.2.0-proto` were ported to C++ as `tempo/0.2.0`, `key/0.2.0` and `octave-check/0.2.0`, in `modules/sv_analysis/src/ml_*` and `include/sv/analysis/ml_*`.
- **Build.** They compile into `sv_analysis` through `modules/sv_ml/module.cmake` (`target_sources`), so the lead's `modules/CMakeLists.txt` is unchanged.
- **Status.** They are **not called by the scanner and store nothing**. They become production methods only when integrated, with method-version rows and the owner's approval.
- **Claims.** Synthetic material only: nothing here says anything about accuracy on real sample libraries.

## Two separate questions, two separate checks

| Check | Question | Reference | Result |
|---|---|---|---|
| **Analytic** (`sv_ai_dsp_report`, ctest `ai_dsp_port_validation_report`) | Is the C++ right on material with known truth? | The parameters of fixtures generated in C++ (`tests/streams/ai-dsp/Synth.h`). These were written independently of the Python generators, with their own noise source, envelopes and voicings | **193 PASS, 0 FAIL, 0 ERROR** at `c49582a` ([record](validation/port/cpp-analytic-report.md)) |
| **Parity** (`prototypes/ai-dsp/port_parity.py` with `sv_ai_dsp_cli`) | Does the C++ compute what the Python reference computes? | The Python reference run on the same float32 samples | **226 of 226 fixtures agree** at `c49582a` ([record](validation/port/parity.md), [JSON](validation/port/parity.json)) |

Parity is **not** evidence of correctness. The C++ was written from the Python, so the two agreeing shows consistency only, which is why the analytic check exists. Each check is reported with its own pass and fail counts.

### Analytic check (193 rows)

- **Tempo:**
  - 80 trimmed loops: 96, 128, 140, 170 and 174 BPM; four patterns; 2 and 4 bars; 44.1 and 48 kHz. Exact tempo within 0.01 BPM, and snapped.
  - 6 swung 4.6 s excerpts: within 4 %, and not snapped.
  - Noise refused, silence silent.
- **Key:** I–IV–V–I in all 24 keys, saw at 44.1 kHz and square at 48 kHz (48 rows, exact key); no key for drums, noise or a single note.
- **Octave check:** saw, square and sine at 5 pitches, with the true f0, twice it and half of it (45 rows); weak fundamentals at −15 and −25 dB (6 rows); octave stacks (3 rows).

### Parity (226 fixtures)

**Tolerances, set before the run:**
- categorical fields exact (gate, key, verdict, snapped, loop beats, onset count, top candidates);
- BPM within 1e-6;
- scores, correlations and ratios within 1e-9;
- tuning (cents) and levels (dB) within 1e-6.

**Largest deviations observed:**

| Quantity | Largest deviation |
|---|---|
| BPM | 0 |
| unsnapped BPM | 1.4e-14 |
| harmonic ratio | 2.1e-13 |
| tuning (cents) | 8.5e-14 |
| sub-octave level (dB) | 1.6e-14 |
| family score | 1.9e-14 |
| all other quantities | ≤ 7.1e-15 |

**What the port reproduces.** The agreement depends on reproducing NumPy and SciPy operations exactly, so `ml_Spectral` reimplements:
- `np.hanning` and the framing;
- `np.fft.rfftfreq`'s bin spacing;
- SciPy's `resample_poly`: the Kaiser β = 5 FIR from `firwin`, its padding and output alignment, and `upfirdn`;
- `scipy.ndimage.median_filter` with `nearest` edges;
- `find_peaks` with height and distance;
- NumPy's linear percentile;
- `np.convolve(…, 'same')`;
- `np.arange`'s float grid.

The FFT is our own radix-2 code; no third-party code was added.

## Unit tests and sanitizers

- **`tests/streams/ai-dsp/test_ml_dsp.cpp`** (6 test cases):
  - the FFT against a direct DFT (error under 1e-12) and its inverse;
  - resampling: output length, DC within the Kaiser design's polyphase ripple (≤ −80 dB; SciPy itself measures −90 dB on 48 → 22.05 kHz), passband within ±0.02 dB (SciPy and the port both measure +0.012 dB at 1,050 Hz), and a 16 kHz alias rejected by more than 40 dB;
  - `find_peaks` plateau and distance semantics;
  - NumPy's percentile and Python's modulo;
  - the three methods on fixtures.
  Two of my first bounds were wrong: exact DC, and ±0.01 dB in the passband. I corrected them to the filter's measured properties, which SciPy shares, and the change is recorded in the commit.
- **Sanitizers.** All Stream D C++ tests, including the ports, passed under ASan and UBSan (`build/asan`, `-DSV_SANITIZE=ON`).

## Limitations

- Synthetic fixtures only. The analytic fixtures share the musical design of the Python ones (drum patterns, I–IV–V–I), though not their code.
- Measured on one compiler and platform (GCC on Linux x86-64, RelWithDebInfo). Other compilers can differ in the last bits; the project does not use fast-math.
- Not timed against any budget: the report prints its run time, which is not a performance figure.
- The open findings of the Python 0.2.0 references apply to the ports too:
  - F-D7, a 4:3 tempo error on a short excerpt;
  - the pad tempo policy (F-D8);
  - none of the pitch findings are ported (the root-note method is not ported yet).

## Reproduce

```sh
tools/dev/locked-build.sh cmake --build build/local -j2 --target sv_tests_ai_dsp sv_ai_dsp_report sv_ai_dsp_cli
./build/local/tests/sv_tests_ai_dsp "[dsp-port]"
./build/local/tests/sv_ai_dsp_report                                   # exit 1 on any FAIL or ERROR
python prototypes/ai-dsp/port_parity.py --cli build/local/tests/sv_ai_dsp_cli --out /tmp/parity
SV_AI_DSP_CLI=build/local/tests/sv_ai_dsp_cli python -m unittest discover -s prototypes/ai-dsp -p 'test_port*.py'
```
