# Break workflow (stream C, D-73) tests: own executable. The module is not in modules/CMakeLists.txt's list
# (the lead's file): these tests and the app include it.
include("${PROJECT_SOURCE_DIR}/modules/sv_breaks/module.cmake")
add_executable(sv_tests_breaks ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_tempo.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_grid.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_target.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_breakout.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_break_view.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_breakout_question.cpp
  ${CMAKE_CURRENT_LIST_DIR}/breaks/test_breakout_service.cpp)
target_link_libraries(sv_tests_breaks PRIVATE sv_breaks_app sv_breaks sv_breaks_editor sv_breaks_out sv_export_app sv_editor sv_virtual sv_render sv_recipe sv_synthetic sv_search sv_library sv_db sv_export sv_audio_io sv_platform sv_core Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_breaks PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_breaks PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/export" "${CMAKE_CURRENT_LIST_DIR}/organisation"
  "${CMAKE_CURRENT_LIST_DIR}/breaks" "${PROJECT_SOURCE_DIR}/tests/integration/export-contracts")
# The references are Python, standard library only; without an interpreter those tests SKIP, they never pass.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  target_compile_definitions(sv_tests_breaks PRIVATE SV_PYTHON3="${Python3_EXECUTABLE}")
else()
  target_compile_definitions(sv_tests_breaks PRIVATE SV_PYTHON3="")
endif()
catch_discover_tests(sv_tests_breaks DISCOVERY_MODE PRE_TEST TEST_PREFIX "breaks: " PROPERTIES TIMEOUT 600)
add_test(NAME "breaks: no tempo detector in the module (source check)"
         COMMAND ${CMAKE_COMMAND} -DMODULE_DIR=${PROJECT_SOURCE_DIR}/modules/sv_breaks -P ${CMAKE_CURRENT_LIST_DIR}/breaks/check_no_detector.cmake)
