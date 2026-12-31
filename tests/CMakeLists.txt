add_executable(sv_tests
  unit/test_main.cpp
  unit/test_core.cpp
  unit/test_db.cpp
  unit/test_audio.cpp
  unit/test_analysis.cpp
  unit/test_library.cpp
  unit/test_search.cpp
  unit/test_engine.cpp
  unit/test_output_report.cpp
  unit/test_exchange_place.cpp
  unit/test_findings.cpp
  unit/test_pitch_and_type.cpp
  unit/test_waveform.cpp
  unit/test_discovery.cpp
  unit/test_upgrade.cpp
  unit/test_measurements.cpp
  unit/test_benchmark.cpp
  unit/test_layout.cpp
  unit/test_midi_inputs.cpp
  unit/test_scanning.cpp
  unit/test_edits.cpp
  unit/test_typed_query.cpp
  unit/test_owner_findings.cpp
  unit/test_add_folders.cpp
  ${PROJECT_SOURCE_DIR}/app/gui/StallMonitor.cpp)
target_link_libraries(sv_tests PRIVATE sv_synthetic sv_core sv_db sv_audio_io sv_analysis sv_platform sv_library sv_search sv_engine sv_waveform Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# JUCE-free layout arithmetic from the app (SV-R17).
target_include_directories(sv_tests PRIVATE "${PROJECT_SOURCE_DIR}/app/gui")
# D-42: the SV-R26 test's lock-timing VFS (tests/unit/LockTiming.h) uses SQLite's VFS interface, so the
# tests see the same SQLite header and library sv_db is built with (the pinned amalgamation, or the
# system SQLite with SV_USE_SYSTEM_SQLITE), on every system. sv_db keeps SQLite private.
target_link_libraries(sv_tests PRIVATE sv_tp_sqlite)
include(Catch)
# The interface-wait checks (SV-R03, SV-R26; tagged [contention] or [responsiveness]) measure how long
# an edit waits for the scanner. Run beside other tests on a small CI machine they also measure the
# other tests' load (on the hosted Windows machine they passed alone in 8 of 8 runs and failed in most
# parallel runs), so they run alone. Their limits are unchanged.
# ADD_TAGS_AS_LABELS: every Catch2 tag is also a ctest label, so a test tagged [print-on-pass] has its
# output printed by CI even when it passes (tests/streams/README.md).
catch_discover_tests(sv_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "~[contention]~[responsiveness]" PROPERTIES TIMEOUT 600 ADD_TAGS_AS_LABELS)
catch_discover_tests(sv_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "[contention],[responsiveness]" PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE ADD_TAGS_AS_LABELS)

add_test(NAME gui_theme_has_no_literal_colours
         COMMAND ${CMAKE_COMMAND} -DGUI_DIR=${PROJECT_SOURCE_DIR}/app/gui -P ${CMAKE_CURRENT_SOURCE_DIR}/gui/check_theme_literals.cmake)

# Integration contracts (lead, D-29): the shared sv::Result (sv_core), the header-only sv_contracts
# module with a trivial mock per contract, and the C1 PCM reader (sv_audio_io). Its own executable, so
# the contracts can be built and checked (also under sanitizers) without the whole Phase 1 suite.
# Each contract header (and sv/core/Result.h) is compiled alone in its own translation unit, so a header
# that misses an include fails the build.
set(SV_CONTRACT_SELF_CONTAINED)
file(GLOB SV_CONTRACT_HEADERS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/modules/sv_contracts/include/sv/contracts/*.h")
foreach(sv_header "${PROJECT_SOURCE_DIR}/modules/sv_core/include/sv/core/Result.h" ${SV_CONTRACT_HEADERS})
  get_filename_component(sv_header_name "${sv_header}" NAME_WE)
  get_filename_component(sv_header_dir "${sv_header}" DIRECTORY)
  get_filename_component(sv_header_group "${sv_header_dir}" NAME)
  set(sv_tu "${CMAKE_CURRENT_BINARY_DIR}/self_contained/${sv_header_group}_${sv_header_name}.cpp")
  file(CONFIGURE OUTPUT "${sv_tu}" CONTENT "#include \"sv/${sv_header_group}/${sv_header_name}.h\"\n" @ONLY)
  list(APPEND SV_CONTRACT_SELF_CONTAINED "${sv_tu}")
endforeach()

add_executable(sv_tests_contracts
  unit/test_main.cpp
  contracts/test_result.cpp
  contracts/test_contracts.cpp
  contracts/test_pcm_reader.cpp
  ${SV_CONTRACT_SELF_CONTAINED})
target_link_libraries(sv_tests_contracts PRIVATE sv_contracts sv_core sv_audio_io sv_db sv_library Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_contracts PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_contracts PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
catch_discover_tests(sv_tests_contracts DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600 ADD_TAGS_AS_LABELS)

add_executable(sv_dsp_report dsp/dsp_report.cpp)
target_link_libraries(sv_dsp_report PRIVATE sv_analysis sv_engine sv_build_flags)
add_test(NAME dsp_validation_report COMMAND sv_dsp_report)

# Parallel streams (D-29): each stream's tests are described in tests/streams/<stream>.cmake (its own
# test executable, sources under tests/streams/<stream>/), so no stream edits this file.
file(GLOB SV_STREAM_TEST_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/streams/*.cmake")
foreach(sv_stream_tests ${SV_STREAM_TEST_FILES})
  include("${sv_stream_tests}")
endforeach()
