# Filter `tg.svf/1` and transient shaper `tg.transient/1`: independent measurement

Written and committed before the product code (Review 09, section 5). Python with NumPy and SciPy.

- `fixtures.py`, `fixtures.json`: 56 separate sounds, the settings and the 24 tones, drawn once from one seed. `fixtures.py` checks the bytes.
- `../svf/reference.py`, `../transient/reference.py`: written from the specifications; no code shared with the product.
- `../svf/measure.py`, `../transient/measure.py`: judge the product through `renderAudio`, by the target `sv_effect_tool`: `measure.py <path of sv_effect_tool>`. Exit 1 when a criterion fails.
- `../svf/decay_bound.c`: how long the specified recursion takes to exact 0 (addendum 1, F7).
- `old_app/`: what earlier commits do with a recipe that holds these stages.
