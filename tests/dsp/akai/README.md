# Reference for package A (Classic Akai style), D-67

- `ref.cpp`: runs `cyclicStretch` of Paula's Revenge, commit `e9348ec2723df1138a1425829bb9d2944d6b3e27`, unchanged and not copied here. Build it beside that repository:
  `g++ -O2 -std=c++20 -I<paula>/Source/engine ref.cpp <paula>/Source/engine/TimeStretch.cpp -o ref`
- `akai_reference.py`: the same three modes written from the description, in double precision, and the comparison of the two.

Measured 29 December 2026: 252 runs (3 modes, 7 ratios, 2 cycle lengths, 3 rates; a sine and generated stereo hits), 0 different lengths, largest difference 6.6e-08 of full scale (single-precision rounding).
The port itself is not written yet. AKAIZER is not touched: its licence is not cleared.
