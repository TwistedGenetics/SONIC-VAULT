# Stream B (library organisation) tests: tests/streams/organisation/. Built as sv_tests_organisation.
if(TARGET sv_virtual)
  add_executable(sv_tests_organisation ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_sortkey.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_organiser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_png.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_backup.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_collection.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_virtual.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_undo_session.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_schema.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_audio_safety.cpp)
  target_link_libraries(sv_tests_organisation PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_synthetic Catch2::Catch2 sv_build_flags)
  target_compile_definitions(sv_tests_organisation PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_tests_organisation PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/organisation")
  # Performance harness (asserts nothing, no thresholds; run by hand, results in the stream's status).
  add_executable(sv_bench_organisation ${CMAKE_CURRENT_LIST_DIR}/organisation/bench_organisation.cpp)
  target_link_libraries(sv_bench_organisation PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_synthetic sv_build_flags)
  target_compile_definitions(sv_bench_organisation PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_BUILD_TYPE="${CMAKE_BUILD_TYPE}")
  target_include_directories(sv_bench_organisation PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/organisation")
  # Robustness harness (differential decoding and mutation campaign; asserts nothing in ctest). Evidence
  # for docs/streams/B-png-decoder-evaluation.md; run by hand, best in the ASan/UBSan build.
  add_executable(sv_fuzz_organisation ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz_organisation.cpp)
  target_link_libraries(sv_fuzz_organisation PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_synthetic sv_build_flags)
  target_compile_definitions(sv_fuzz_organisation PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_fuzz_organisation PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/organisation")
  catch_discover_tests(sv_tests_organisation DISCOVERY_MODE PRE_TEST TEST_PREFIX "organisation: " ADD_TAGS_AS_LABELS PROPERTIES TIMEOUT 600)
endif()
