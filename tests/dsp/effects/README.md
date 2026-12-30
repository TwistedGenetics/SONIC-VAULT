# Filter `tg.svf/1` and transient shaper `tg.transient/1`: independent measurement

Written and committed before the product code (Review 09, section 5). Python with NumPy and SciPy.

- `fixtures.py`, `fixtures.json`: 56 separate sounds, the settings and the 24 tones, drawn once from one seed. `fixtures.py` checks the bytes.
- `../svf/reference.py`, `../transient/reference.py`: written from the specifications; no code shared with the product.
- `../svf/measure.py`, `../transient/measure.py`: judge the product through `renderAudio`, by the target `sv_effect_tool`: `measure.py <path of sv_effect_tool>`. Exit 1 when a criterion fails.
- `../svf/decay_bound.c`: how long the specified recursion takes to exact 0 (addendum 1, F7).
- `quiet.py`: length, finite results, what is left at the end and the time offline, after loud sound and with tiny numbers (Review 10, decision 6).
- `old_app/probe.cpp`, `run.sh`: what the modules of earlier commits do with a recipe that holds these stages. `gate.cpp`, `gate.sh`, `run_gate.py`: the same with a whole library (Review 10, decision 7).
