# Reference for package A (Classic Akai style), D-67

- `ref.cpp`: runs `cyclicStretch` of Paula's Revenge, commit `e9348ec2723df1138a1425829bb9d2944d6b3e27`, unchanged and not copied here. Build it beside that repository:
  `g++ -O2 -std=c++20 -I<paula>/Source/engine ref.cpp <paula>/Source/engine/TimeStretch.cpp -o ref`
- `akai_reference.py`: the same three modes written from the description, in double precision, and the comparison of the two.

Measured 29 December 2026: 252 runs (3 modes, 7 ratios, 2 cycle lengths, 3 rates; a sine and generated stereo hits), 0 different lengths, largest difference 6.6e-08 of full scale (single-precision rounding).
AKAIZER is not touched: its licence is not cleared.

- `port.cpp`: runs the app's port (target `sv_akai_port`). `measure.py`: criteria A2 to A6 and A8; results in `docs/research/editor/D67-A.md`.
  `measure.py PORT REF WORKDIR DSPLAB_SRC`; exit code 1 while a criterion fails (A4 and A6 do).
- `make_golden.py`: wrote `tests/streams/editor/data/akai_original.s16` with the original program.
- `ties.py`, `tie_runs.cpp`, `build_ties.sh`: how the choice between equally good joins depends on the build, and the prototype `AkaiStretch2` of `/2` (test tree only; D-70). Results: `docs/research/editor/D70-A.md`.
- `character.py`: criteria P1 to P4, L1 to L3, T1 to T3 of `docs/research/editor/AKAI-CHARACTER-CRITERIA-1.md` (Review 09). `validate` first, then the product; `report` prints the verdicts. Results: `docs/research/editor/D69-A.md`.
- `chain.py`, `chain_runs.cpp`, `build_chain.sh`: Repitch in front of Revised, through the app's own renderer, in many builds and in the app's link order (D-71). Results: `docs/research/editor/D71-A.md`.
- `app_link.cpp`, `app/AkaiChainCheck.h`: the 72 chain values from a program linked as the app is (ctest), and from the app itself: `SonicVault --akai-chain tests/streams/editor/data` (D-73, ADR-0045).
- `kept_copies.py BUILD TARGET...`: which object file each r8brain function of a program comes from. `sv_akai_chain_app_link` is `chain_runs.cpp` linked as the app; `APPLINK=<list>` gives such programs to `build_chain.sh`.
- `score_runs.cpp`: the pitch-variant score with the resampler fused and not fused.
- `source_runs.cpp`, `sources.py`: MP3, Ogg, FLAC, AIFF and WAV through reader, Repitch, Akai, effects, preview, change of rate and pitch score, compared between builds. Results: `docs/research/editor/D73-A.md`.
