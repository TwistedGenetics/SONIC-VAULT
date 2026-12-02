# Stream E (similarity and large-scale indexing): sv_similarity, a domain library without GUI code.
# Included by modules/CMakeLists.txt (D-29 hook). Depends only on sv_core; it never includes JUCE,
# sv_engine, sv_dsp or sv_render (shared rule 1), and the audio engine never includes it.
sv_module(sv_similarity
  SOURCES sv_similarity/src/VectorStore.cpp
          sv_similarity/src/VectorIndex.cpp
          sv_similarity/src/MockEmbedding.cpp
          sv_similarity/src/Fingerprint.cpp
          sv_similarity/src/NearDuplicates.cpp
  DEPS sv_core)
# The mock embedding provider must reproduce the Python reference's golden values bit for bit: no
# fused multiply-add contraction in that file (the project never uses fast-math anywhere).
if(NOT MSVC)
  set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity/src/MockEmbedding.cpp"
    PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
