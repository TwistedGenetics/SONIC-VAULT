# sv_dsp (Stream C): editor and renderer processing. Deterministic arithmetic for hashed render
# paths (DetMath), fade curves (tg.fade/1), zero-crossing search (tg.zero-crossing/1).
# No GUI, database, file-system or ML code (SHARED-ARCHITECTURE §3.1).
sv_module(sv_dsp
SOURCES sv_dsp/src/DetMath.cpp sv_dsp/src/Fades.cpp sv_dsp/src/ZeroCrossing.cpp sv_dsp/src/Onsets.cpp sv_dsp/src/LoopCrossfade.cpp sv_dsp/src/ColumnPeaks.cpp sv_dsp/src/TruePeak.cpp sv_dsp/src/Spectrum.cpp sv_dsp/src/Loudness.cpp sv_dsp/src/Biquad.cpp sv_dsp/src/Eq.cpp sv_dsp/src/StereoWidth.cpp sv_dsp/src/SideLevel.cpp sv_dsp/src/Vintage.cpp sv_dsp/src/AkaiStretch.cpp sv_dsp/src/Svf.cpp sv_dsp/src/Transient.cpp sv_dsp/src/SliceFit.cpp
  DEPS sv_core)
# Bit-identical renders on every compiler: no fused multiply-add contraction (doc 11 §2.1).
target_compile_options(sv_dsp PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
