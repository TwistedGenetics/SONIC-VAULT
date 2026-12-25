# Stream E (similarity) tests: own Catch2 executable (D-29 hook; see tests/streams/README.md), plus the
# measurement program sv_similarity_bench (built, not run by ctest).
if(TARGET sv_similarity)
  add_executable(sv_tests_similarity ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_vector_store.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_index.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_mock.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_fingerprint.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_near_duplicates.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_kinds.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_index_file.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_pitch_invariant.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_pitch_variant.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_hnsw.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_keep_decisions.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_classification.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity/test_spectral_summary.cpp)
  target_link_libraries(sv_tests_similarity PRIVATE sv_similarity sv_core Catch2::Catch2 sv_build_flags)
  target_compile_definitions(sv_tests_similarity PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_tests_similarity PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/similarity")
  # The parity tests print their per-case comparison with the Python reference (fingerprint bits, recall,
  # resampler error); labelled print-on-pass, so CI shows it on macOS, Windows and Linux. Generated data only.
  catch_discover_tests(sv_tests_similarity DISCOVERY_MODE PRE_TEST TEST_SPEC "~[parity]" TEST_PREFIX "similarity: " PROPERTIES TIMEOUT 600)
  catch_discover_tests(sv_tests_similarity DISCOVERY_MODE PRE_TEST TEST_SPEC "[parity]" TEST_PREFIX "similarity: "
                       PROPERTIES TIMEOUT 600 LABELS print-on-pass)

  add_executable(sv_similarity_bench ${CMAKE_CURRENT_LIST_DIR}/similarity/bench_similarity.cpp)
  target_link_libraries(sv_similarity_bench PRIVATE sv_similarity sv_core sv_build_flags)
endif()
