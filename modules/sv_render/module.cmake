# sv_render (Stream C): deterministic offline renderer (doc 11 §2) and contract render/1.0.
# Render.cpp and Encode.cpp are pure (no file system); Renderer.cpp holds the C4 file renderer and
# the PCM sources (sv_audio_io, read-only). No GUI, database or ML code.
sv_module(sv_render
SOURCES sv_render/src/Render.cpp sv_render/src/TimeStage.cpp sv_render/src/FilterStage.cpp sv_render/src/TransientStage.cpp sv_render/src/Encode.cpp sv_render/src/PeakReport.cpp sv_render/src/Renderer.cpp sv_render/src/SliceStage.cpp
  DEPS sv_core sv_contracts sv_recipe sv_dsp
  PRIVATE_DEPS sv_tp_r8brain)
# Bit-identical renders on every compiler: no fused multiply-add contraction (doc 11 §2.1).
target_compile_options(sv_render PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
