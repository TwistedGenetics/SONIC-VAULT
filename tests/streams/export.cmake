# Stream F (export) tests: own Catch2 executable (D-29 hook; see tests/streams/README.md).
add_executable(sv_tests_export ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_unicode.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_naming.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_error_words.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_planner.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_folder_export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_zip_export.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_profiles.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_render_cache.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_programs.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_staging.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_persistence.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_rendering.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_smpl_chunk.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_run_program.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_pack_qa.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_destination_case.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_destination_paths.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_real_disk_full.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_kit.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_database.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_verify.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_pack_builder.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_destination_names.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_failure_safety.cpp
  ${CMAKE_CURRENT_LIST_DIR}/export/test_export_transaction.cpp)
# Linked by the tests only; sv_export uses none of them: sv_db (persistence rows are checked against the real schema),
# sv_audio_io (the real C1 provider, PcmReader, gives the fixtures' PCM hashes and the C4 mock's sources) and
# sv_platform (the shared tests/unit/TestSupport.h includes its header since develop f1a4571).
# sv_export_db and sv_library: the catalogue and the cache mirror run on a library scanned by Phase 1 (test_database.cpp).
target_link_libraries(sv_tests_export PRIVATE sv_export sv_export_db sv_core sv_db sv_library sv_audio_io sv_platform Catch2::Catch2 sv_build_flags)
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
# The JSON-schema validation needs the optional jsonschema package of the interpreter found here (the
# system one in CI). It runs as its own test so that, without jsonschema, ctest reports it as Skipped
# (exit 77, reason printed) instead of hiding the skip inside a passing suite.
if(Python3_Interpreter_FOUND)
  add_test(NAME "export: profiles and proposed schema (python)"
           COMMAND ${Python3_EXECUTABLE} -I -m unittest discover -s ${PROJECT_SOURCE_DIR}/prototypes/export -p "test_*.py" -v)
  add_test(NAME "export: profiles against the JSON schema (python jsonschema)"
           COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/prototypes/export/profile_schema_check.py)
  set_tests_properties("export: profiles against the JSON schema (python jsonschema)" PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Phase 2 exit measurement (not a test; run by hand): sv_export_bench [work folder] [runs]
add_executable(sv_export_bench ${CMAKE_CURRENT_LIST_DIR}/export/bench_export.cpp)
target_link_libraries(sv_export_bench PRIVATE sv_export sv_core sv_audio_io sv_platform sv_build_flags)
target_include_directories(sv_export_bench PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/export")
if(Python3_Interpreter_FOUND)
  target_compile_definitions(sv_export_bench PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_PYTHON3="${Python3_EXECUTABLE}")
else()
  target_compile_definitions(sv_export_bench PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_PYTHON3="")
endif()

# MPC Live 3 verification test pack (not a test; run by hand): sv_export_testpack <output folder>
add_executable(sv_export_testpack ${CMAKE_CURRENT_LIST_DIR}/export/make_test_pack.cpp)
target_link_libraries(sv_export_testpack PRIVATE sv_export sv_core sv_audio_io sv_platform sv_build_flags)
target_include_directories(sv_export_testpack PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/export")
if(Python3_Interpreter_FOUND)
  target_compile_definitions(sv_export_testpack PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_PYTHON3="${Python3_EXECUTABLE}")
else()
  target_compile_definitions(sv_export_testpack PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_PYTHON3="")
endif()

# Failure safety (D-52): a separate program that ends itself, without clean-up, in the middle of an export.
add_executable(sv_export_abort_helper ${CMAKE_CURRENT_LIST_DIR}/export/export_abort_helper.cpp)
target_link_libraries(sv_export_abort_helper PRIVATE sv_export sv_core sv_audio_io sv_platform sv_build_flags)
target_include_directories(sv_export_abort_helper PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/export")
target_compile_definitions(sv_export_abort_helper PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SV_PYTHON3="")
target_compile_definitions(sv_tests_export PRIVATE SV_EXPORT_ABORT_HELPER="$<TARGET_FILE:sv_export_abort_helper>")
add_dependencies(sv_tests_export sv_export_abort_helper)
