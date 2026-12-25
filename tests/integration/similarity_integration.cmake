# Inter-stream integration test "Similarity" (docs/parallel/INTEGRATION-TESTS.md, D-48), Streams D and E:
# D's C2 1.2 provider -> E's EmbeddingCatalog -> migration 0011's `embeddings` on a schema-12 database, and
# D-46's "Keep my earlier decisions" over that database. Integration branches only: it needs sv_ml (D),
# sv_render (C, the canonical PCM hash), sv_db with migrations 0009 to 0012 and sv_similarity (E).
# Included by tests/streams/similarity_integration.cmake (the streams glob in tests/CMakeLists.txt), so no
# lead-owned file is edited; file names start with "similarity_" (Stream F adds its own tests here).
if(TARGET sv_similarity AND TARGET sv_ml AND TARGET sv_render AND TARGET sv_db)
  add_executable(sv_tests_similarity_integration ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_c2_storage_and_keep.cpp)
  target_link_libraries(sv_tests_similarity_integration PRIVATE sv_similarity sv_ml sv_render sv_db sv_core Catch2::Catch2 sv_build_flags)
  target_compile_definitions(sv_tests_similarity_integration PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_tests_similarity_integration PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
  catch_discover_tests(sv_tests_similarity_integration DISCOVERY_MODE PRE_TEST TEST_PREFIX "integration similarity: "
                       PROPERTIES TIMEOUT 600 LABELS integration)
endif()
