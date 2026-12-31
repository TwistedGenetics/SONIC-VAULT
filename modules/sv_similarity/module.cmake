# Stream E (similarity and large-scale indexing): sv_similarity, a domain library without GUI code.
# Included by modules/CMakeLists.txt (D-29 hook). Depends on sv_core and sv_contracts, and privately on
# r8brain-free-src (MIT, header-only, already in the tree for sv_engine) for the pitch-variant check's
# restoration (sv_similarity_restore, below); it never includes JUCE, sv_engine, sv_dsp or sv_render (shared rule 1), and the audio
# engine never includes it.
# ADR-0045: the only file here that sees r8brain, in a target of its own. sv_tp_r8brain turns fused arithmetic off for its users; on the whole
# module that would change the last bits of STORED vectors and fingerprints on Apple Silicon, under an unchanged method name.
add_library(sv_similarity_restore STATIC "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity/src/Restore.cpp")
target_link_libraries(sv_similarity_restore PRIVATE sv_tp_r8brain sv_build_flags)
set_target_properties(sv_similarity_restore PROPERTIES FOLDER modules)
sv_module(sv_similarity
  SOURCES sv_similarity/src/VectorStore.cpp
          sv_similarity/src/VectorIndex.cpp
          sv_similarity/src/IndexFile.cpp
          sv_similarity/src/IvfFlat.cpp
          sv_similarity/src/RowIds.cpp
          sv_similarity/src/Hnsw.cpp
          sv_similarity/src/MockEmbedding.cpp
          sv_similarity/src/Fingerprint.cpp
          sv_similarity/src/PitchInvariant.cpp
          sv_similarity/src/PitchVariant.cpp
          sv_similarity/src/NearDuplicates.cpp
          sv_similarity/src/Kinds.cpp
          sv_similarity/src/EmbeddingCatalog.cpp
          sv_similarity/src/KeepDecisions.cpp
          sv_similarity/src/Classification.cpp
          sv_similarity/src/SpectralSummary.cpp
          sv_similarity/src/SimilarityFeatures.cpp
  DEPS sv_core sv_contracts
  PRIVATE_DEPS sv_similarity_restore)
# The kernels rely on auto-vectorisation without fast-math (fixed lanes and summation order, so results
# do not depend on it). GCC 13 vectorises them at -O3, not under -O2's "very cheap" cost model (checked
# with -fopt-info-vec); MSVC's /O2 vectoriser needs nothing extra. -O3 never enables fast-math.
if(NOT MSVC)
  target_compile_options(sv_similarity PRIVATE -O3)
  target_compile_options(sv_similarity_restore PRIVATE -O3)
endif()
# The mock embedding provider must reproduce the Python reference's golden values bit for bit: no
# fused multiply-add contraction in that file (the project never uses fast-math anywhere).
# The vector kernels (VectorStore.cpp) likewise: without contraction, an arm64 compiler would fuse the lane
# multiply-adds, and the exact scores would differ from x86-64's in the last bit.
if(NOT MSVC)
  set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity/src/MockEmbedding.cpp"
                              "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity/src/VectorStore.cpp"
    PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

# sv_similarity_service (Stream E, session of 15 December 2026): similarity in the integrated app, over the
# library database. The background indexer (feature vectors into feature_vectors, migration 0011; a rebuildable
# cache file of fingerprints and verified pairs), the near-duplicate groups (duplicate_groups kind 'near'), your
# pair decisions (near_duplicate_decisions) and the queries the interface makes. Its sources live in
# modules/sv_similarity_service/, outside this folder, so that sv_similarity itself keeps no database access
# and no file write of its own (test_kinds.cpp scans this folder for both); the service has its own source scan
# (tests/streams/similarity_service/test_service_invariants.cpp).
if(TARGET sv_db AND TARGET sv_audio_io AND TARGET sv_library)
  add_library(sv_similarity_service STATIC "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity_service/src/LibrarySimilarity.cpp"
              "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity_service/src/KeepDecisionsDb.cpp"
              "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity_service/src/DuplicateReview.cpp")
  target_include_directories(sv_similarity_service PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/sv_similarity_service/include")
  # sv_library is public: KeepDecisionsDb.h maps library::AudioHashSuccession (migration 0014, Stream A)
  target_link_libraries(sv_similarity_service PUBLIC sv_similarity sv_core sv_library PRIVATE sv_db sv_audio_io sv_contracts sv_build_flags)
  set_target_properties(sv_similarity_service PROPERTIES FOLDER modules)
endif()
