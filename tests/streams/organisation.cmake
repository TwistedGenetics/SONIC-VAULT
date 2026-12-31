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
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_audio_safety.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_worker.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_slices.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_slice_links.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_virtual_edits.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_backup_acceptance.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_sorted_view.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_undo_property.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_removed_samples.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_groups.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_icon_import.cpp)
  # sv_editor: Stream C's real recipe store behind the slice commands' adapter (test_slices.cpp, D-40).
  target_link_libraries(sv_tests_organisation PRIVATE sv_virtual sv_editor sv_recipe sv_search sv_library sv_db sv_core sv_synthetic Catch2::Catch2 sv_build_flags)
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

  # Stream B's GUI never hands juce::String a UTF-8 literal it reads as ASCII (mojibake such as
  # "counting\xE2\x80\xA6" drawn as "counting" and three Latin-1 characters; found on screen 05, D-51).
  add_test(NAME "organisation: GUI text literals with UTF-8 escapes are never read as ASCII by juce String"
           COMMAND ${CMAKE_COMMAND} -DGUI_DIR=${PROJECT_SOURCE_DIR}/app/gui -P ${CMAKE_CURRENT_LIST_DIR}/organisation/check_gui_utf8_literals.cmake)
  set_tests_properties("organisation: GUI text literals with UTF-8 escapes are never read as ASCII by juce String" PROPERTIES LABELS "organisation;source-check")

  # ADR-0041, Review 10: every connection is made in one place, which guards the slice links; nothing takes the guard away (source check).
  add_test(NAME "organisation: every library connection carries the slice link rule: no source goes round it"
           COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/organisation/check_slice_guard.cmake)
  set_tests_properties("organisation: every library connection carries the slice link rule: no source goes round it" PROPERTIES LABELS "organisation;source-check")

  # The fuzz harnesses as ordinary tests (Linux: the harnesses use ELF weak symbols): every committed seed
  # (fuzz/seeds, minimised by run.sh) and named regression input (fuzz/regressions, inputs that once failed)
  # is replayed through its harness, whose invariants abort on any failure.
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    foreach(h png backup collection)
      add_executable(sv_fuzz_replay_${h} ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/harness_${h}.cpp ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/replay.cpp)
      target_link_libraries(sv_fuzz_replay_${h} PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_contracts sv_synthetic)
      target_compile_definitions(sv_fuzz_replay_${h} PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
      target_include_directories(sv_fuzz_replay_${h} PRIVATE "${PROJECT_SOURCE_DIR}/tools/svault" "${PROJECT_SOURCE_DIR}/modules/sv_virtual/src")
      add_test(NAME "organisation: fuzz seeds and regression inputs replay through the ${h} harness"
               COMMAND sv_fuzz_replay_${h} ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/seeds/${h} ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/regressions/${h})
      set_tests_properties("organisation: fuzz seeds and regression inputs replay through the ${h} harness" PROPERTIES LABELS "organisation;fuzz-replay" TIMEOUT 600)
    endforeach()
  endif()

  # Coverage-guided fuzzing with libFuzzer (Review 02, E-115; doc 15: portable-collection import): off by
  # default; needs clang with compiler-rt (Ubuntu: libclang-rt-18-dev). For example
  #   cmake -DSV_ORG_LIBFUZZER=ON -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ...
  #   sv_fuzz_png -max_total_time=600 tests/streams/organisation/fuzz/corpus/png tests/streams/organisation/fixtures/png
  # The code under test is compiled into each harness with the fuzzer's coverage instrumentation (and
  # ASan/UBSan); the rest links from the uninstrumented libraries, whose copies of those files the
  # linker then leaves out. tests/streams/organisation/fuzz/run.sh builds the same harnesses without CMake,
  # with libFuzzer ("libfuzzer") or, where no libFuzzer runtime exists, with an in-house driver.
  option(SV_ORG_LIBFUZZER "Build Stream B's libFuzzer harnesses (clang)" OFF)
  if(SV_ORG_LIBFUZZER)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      message(FATAL_ERROR "SV_ORG_LIBFUZZER needs clang (-fsanitize=fuzzer)")
    endif()
    set(_org ${PROJECT_SOURCE_DIR}/modules/sv_virtual/src)
    set(_fuzz_src_png ${_org}/Png.cpp)
    set(_fuzz_src_backup ${_org}/Png.cpp ${_org}/Backup.cpp ${_org}/Internal.cpp ${_org}/Icons.cpp ${_org}/ChangeSet.cpp
        ${PROJECT_SOURCE_DIR}/modules/sv_search/src/SmartQuery.cpp)
    set(_fuzz_src_collection ${_fuzz_src_backup} ${_org}/Collection.cpp ${_org}/Zip.cpp)
    foreach(h png backup collection)
      add_executable(sv_fuzz_${h} ${CMAKE_CURRENT_LIST_DIR}/organisation/fuzz/harness_${h}.cpp ${_fuzz_src_${h}})
      target_compile_options(sv_fuzz_${h} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
      target_link_options(sv_fuzz_${h} PRIVATE -fsanitize=fuzzer,address,undefined)
      target_link_libraries(sv_fuzz_${h} PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_contracts sv_synthetic)
      target_compile_definitions(sv_fuzz_${h} PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
      target_include_directories(sv_fuzz_${h} PRIVATE "${PROJECT_SOURCE_DIR}/tools/svault" "${PROJECT_SOURCE_DIR}/modules/sv_virtual/src")
    endforeach()
  endif()
endif()
