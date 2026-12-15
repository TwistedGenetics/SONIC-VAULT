# sv_ml (Stream D, phase-4/ai-dsp): ML interfaces. Included by modules/CMakeLists.txt (D-29 hook), so
# sv_module() and the paths below are relative to modules/.
# Contract C2 (embedding/1.1, aliased from sv_contracts) and its deterministic reference provider for tests; the model registry (manifest,
# SHA-256 verification, licence gate, no download) and the inference interface, with a dummy runtime for tests
# (testing/LinearRuntime). No ML runtime is linked:
# runtimes and models are proposals in docs/research/ai-dsp/ until the licence and dependency registers
# accept them.
sv_module(sv_ml
  SOURCES sv_ml/src/Embedding.cpp sv_ml/src/BandEnergyProvider.cpp sv_ml/src/Registry.cpp sv_ml/src/LinearRuntime.cpp
  DEPS sv_core sv_contracts)

# Stream D's DSP method ports in sv_analysis (module ownership register: modules/sv_analysis/src/ml_* and
# include/sv/analysis/ml_*): tempo/0.2.0, key/0.2.0, octave-check/0.2.0, root-note/0.3.0 (with pitch-track/0.2.0
# and polyphony/0.2.0) and their spectral helpers. Added to the
# existing sv_analysis target here so the lead-owned modules/CMakeLists.txt does not change; the lead may move
# these lines there at integration. Called by the scanner's suggestion pass (sv_library ml_Suggestions.cpp, below).
target_sources(sv_analysis PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_Spectral.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_Tempo.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_Key.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_OctaveCheck.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_Partials.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_RootNote.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_WrittenNote.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/sv_analysis/src/ml_SuggestionMethods.cpp")

# D-51 item 1: the suggestion pass in the integrated app (tempo, key, root-note and octave-check results stored as
# suggestions, never as values). A Stream D file in sv_library (ml_ prefix), added here so the lead-owned
# modules/CMakeLists.txt does not change; it uses only sv_library's existing dependencies. The scanner runs it when
# ScanOptions::suggestions is set (the app sets it).
target_sources(sv_library PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/sv_library/src/ml_Suggestions.cpp")
