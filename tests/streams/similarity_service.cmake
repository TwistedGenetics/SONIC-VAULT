# Stream E (session of 15 December 2026): tests of sv_similarity_service, the similarity service the integrated
# app links, through the real schema (a library database created and migrated by sv_db), real WAV files written
# by an independent writer (tests/unit/TestSupport.h), the real scanner and contract C1's reader. Labels:
# "similarity" and "integration"; the threading test also carries "threads" (run under ThreadSanitizer).
if(TARGET sv_similarity_service)
  add_executable(sv_tests_similarity_service ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_service/test_library_similarity.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_service/test_service_invariants.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_service/test_keep_preview.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_service/test_duplicate_review.cpp
    ${CMAKE_CURRENT_LIST_DIR}/similarity_service/bench_service.cpp)
  # the scale bench (hidden) seeds a catalogue with svault's synthetic rows: only where that library is built
  if(TARGET sv_synthetic)
    target_sources(sv_tests_similarity_service PRIVATE ${CMAKE_CURRENT_LIST_DIR}/similarity_service/bench_scale.cpp)
    target_link_libraries(sv_tests_similarity_service PRIVATE sv_synthetic)
    target_include_directories(sv_tests_similarity_service PRIVATE "${CMAKE_CURRENT_LIST_DIR}/similarity")
  endif()
  target_link_libraries(sv_tests_similarity_service PRIVATE sv_similarity_service sv_similarity sv_library sv_db sv_audio_io sv_platform sv_core
                        Catch2::Catch2 sv_build_flags)
  target_compile_definitions(sv_tests_similarity_service PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_tests_similarity_service PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
  catch_discover_tests(sv_tests_similarity_service DISCOVERY_MODE PRE_TEST TEST_PREFIX "similarity service: "
                       PROPERTIES TIMEOUT 900 LABELS "similarity;integration")
endif()
