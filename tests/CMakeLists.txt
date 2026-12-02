add_executable(sv_tests
  unit/test_main.cpp
  unit/test_core.cpp
  unit/test_db.cpp
  unit/test_audio.cpp
  unit/test_analysis.cpp
  unit/test_library.cpp
  unit/test_search.cpp
  unit/test_engine.cpp
  unit/test_findings.cpp
  unit/test_pitch_and_type.cpp
  unit/test_waveform.cpp
  unit/test_discovery.cpp
  unit/test_upgrade.cpp
  unit/test_measurements.cpp
  unit/test_benchmark.cpp
  unit/test_layout.cpp
  unit/test_scanning.cpp
  unit/test_edits.cpp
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
catch_discover_tests(sv_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "~[contention]~[responsiveness]" PROPERTIES TIMEOUT 600)
catch_discover_tests(sv_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "[contention],[responsiveness]" PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)

add_test(NAME gui_theme_has_no_literal_colours
         COMMAND ${CMAKE_COMMAND} -DGUI_DIR=${PROJECT_SOURCE_DIR}/app/gui -P ${CMAKE_CURRENT_SOURCE_DIR}/gui/check_theme_literals.cmake)

add_executable(sv_dsp_report dsp/dsp_report.cpp)
target_link_libraries(sv_dsp_report PRIVATE sv_analysis sv_engine sv_build_flags)
add_test(NAME dsp_validation_report COMMAND sv_dsp_report)
