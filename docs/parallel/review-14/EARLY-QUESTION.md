# One early question for the reviewer (before package 14)

31 December 2026, D-74. It decides whether the shaper's controls can be in the next candidate. Everything else goes on.

**The shaper's 48 of 672 cannot be passed by any method, because two rules contradict each other.**

- **The criterion as first written** (SPEC-TRANSIENT-1, addendum 1): no result may be tiny, that is, not 0 and under 2^-126.
- **Reviews 10, 11 and 12:** a source value that is already tiny must not be set to 0 or changed.
- **Smallest example:** a source frame of 2^-130 with attack +12 dB. Every gain from -12 to +12 dB leaves it under 2^-126, and 0 is forbidden.

**What fails:** 4 of 56 separate sounds, at all 12 settings each. Their own decay ends in tiny values, 560 to 791 ms after the hit. There the gain is exactly 0 dB and the values come out as they went in. **New tiny values: 0. Changed values: 0.** These numbers are from the Python reference; the product is being measured.

**Question:** which one is the gate for showing the shaper's controls?
- **(a)** Review 10's source condition: no *new* tiny values (0 of 672, passes). The 48 stay recorded as FAIL of the first wording. *The implementer's recommendation.*
- **(b)** A new version `tg.transient/2` that sets tiny source values to 0. It would pass the first wording and take back the ruling that source values are kept.

Until the answer the shaper stays FAIL and its controls are built but hidden.
