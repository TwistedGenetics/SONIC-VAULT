# sv_ml (Stream D, phase-4/ai-dsp): ML interfaces. Included by modules/CMakeLists.txt (D-29 hook), so
# sv_module() and the paths below are relative to modules/.
# Contract C2 (embedding/1.0) and its deterministic reference provider for tests. No ML runtime is linked:
# runtimes and models are proposals in docs/research/ai-dsp/ until the licence and dependency registers
# accept them.
sv_module(sv_ml
  SOURCES sv_ml/src/Embedding.cpp sv_ml/src/BandEnergyProvider.cpp
  DEPS sv_core)
