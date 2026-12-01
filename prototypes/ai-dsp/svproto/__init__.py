"""Stream D (phase-4/ai-dsp) isolated DSP prototypes for SONIC-VAULT.

PROTOTYPES ONLY. Nothing here is product code, nothing writes to a library or a database, and no result
from these modules is an accuracy claim about real sample libraries: every measurement is on generated
material with analytically known ground truth (see docs/research/ai-dsp/VALIDATION.md).

Modules:
    signals     deterministic generators with known ground truth (tones, chords, drums, patterns)
    spectral    STFT, peaks and chroma helpers (NumPy only)
    key         key/0.1.0-proto   chroma + key-profile correlation with gates
    tempo       tempo/0.1.0-proto onset-strength periodicity with loop-length snapping
    pitch       pitch-track/0.1.0-proto (pYIN-style), octave-check/0.1.0-proto, polyphony/0.1.0-proto,
                root-note/0.1.0-proto
    classify    classifier/0.1.0-proto DSP-feature baseline on generated classes (evaluation machinery)
    validation  DSP-Lab-compatible records (PASS/FAIL/ERROR/SKIP; missing data is ERROR)
"""
