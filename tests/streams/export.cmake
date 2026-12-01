# Stream F (export) tests: own Catch2 executable (D-29 hook; see tests/streams/README.md).
add_executable(sv_tests_export ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_unicode.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_naming.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_planner.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_folder_export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_zip_export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_profiles.cpp)
target_link_libraries(sv_tests_export PRIVATE sv_export sv_core Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_export PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_export PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/export")

# The ZIP read-back is independent of the C++ writer: Python's zipfile and hashlib. If no interpreter is
# found the read-back tests report SKIP (never PASS).
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  target_compile_definitions(sv_tests_export PRIVATE SV_PYTHON3="${Python3_EXECUTABLE}")
else()
  target_compile_definitions(sv_tests_export PRIVATE SV_PYTHON3="")
endif()
catch_discover_tests(sv_tests_export DISCOVERY_MODE PRE_TEST TEST_PREFIX "export: " PROPERTIES TIMEOUT 600)

# Device profiles and the proposed schema: Python standard library only (prototypes/export).
if(Python3_Interpreter_FOUND)
  add_test(NAME "export: profiles and proposed schema (python)"
           COMMAND ${Python3_EXECUTABLE} -I -m unittest discover -s ${PROJECT_SOURCE_DIR}/prototypes/export -p "test_*.py" -v)
endif()
