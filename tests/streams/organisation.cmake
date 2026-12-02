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

  # Coverage-guided fuzzing with libFuzzer (Review 02, E-115): off by default; needs clang with compiler-rt.
  # cmake -DSV_ORG_LIBFUZZER=ON -DCMAKE_CXX_COMPILER=clang++ ... ; then e.g.
  #   sv_fuzz_png -max_total_time=600 tests/streams/organisation/fuzz/corpus/png tests/streams/organisation/fixtures/png
  # Where no libFuzzer runtime exists (this sandbox), tests/streams/organisation/fuzz/run.sh drives the same
  # harnesses with an in-house coverage-guided loop.
  option(SV_ORG_LIBFUZZER "Build Stream B's libFuzzer harnesses (clang)" OFF)
  if(SV_ORG_LIBFUZZER)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      message(FATAL_ERROR "SV_ORG_LIBFUZZER needs clang (-fsanitize=fuzzer)")
    endif()
    foreach(h png backup)
      add_executable(sv_fuzz_${h} ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/harness_${h}.cpp)
      target_compile_options(sv_fuzz_${h} PRIVATE -fsanitize=fuzzer,address,undefined)
      target_link_options(sv_fuzz_${h} PRIVATE -fsanitize=fuzzer,address,undefined)
      target_link_libraries(sv_fuzz_${h} PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_synthetic)
      target_compile_definitions(sv_fuzz_${h} PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
      target_include_directories(sv_fuzz_${h} PRIVATE "${PROJECT_SOURCE_DIR}/tools/svault" "${PROJECT_SOURCE_DIR}/modules/sv_virtual/src")
    endforeach()
  endif()
endif()
