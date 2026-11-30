# ADR-0004 — Resampling, repitching and time stretching

Status: **Proposed**; the stretcher choice is confirmed by measurement and listening in Phase 3.

## Decision
- **Real-time voices (audition, keyboard):** own polyphase windowed-sinc interpolator with precomputed Kaiser-windowed kernels (variable ratio, cut-off following the ratio when pitching up to prevent aliasing). Two quality levels (e.g. 16 and 32 zero-crossings — final values set by measurement and CPU budget).
- **Offline render/export SRC:** r8brain-free-src (MIT) for fixed-ratio conversion; the repitch stage uses the same sinc design as the voices but with a longer kernel and double precision.
- **Transparent pitch/time:** Signalsmith Stretch (MIT) as default, behind an `IStretcher` interface so Bungee (MPL-2.0) or a commercially licensed engine (Rubber Band R3, élastique) can be added.
- **Character modes:** Paula's Revenge Akai CLASSIC and AKAIZER cyclic stretch, ported with their golden tests.
- Acceptance targets follow the DSP-Lab draft (high-quality SRC: < 0.01 dB passband ripple, ≥ 100 dB stop-band rejection in defined bands) and are reported per mode; real-time mode targets are documented separately (spec §24).

## Rejected
Rubber Band as default (GPL unless a commercial licence is bought); libsamplerate for voices (not designed for per-voice variable-ratio real-time use with our latency budget); linear/Hermite interpolation (aliasing; see Paula's Revenge assessment).
