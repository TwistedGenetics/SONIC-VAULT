# INTEGRATION BRANCH ONLY (INTEGRATION-TESTS.md rows "Export" and "Contracts"; D-48). Never on develop or a
# stream branch: these tests link every stream's module and run each contract against its real provider.
# Included by tests/CMakeLists.txt's glob of tests/streams/*.cmake, so no shared file is edited.
add_executable(sv_tests_integration_export_contracts ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${PROJECT_SOURCE_DIR}/tests/integration/export-contracts/test_export_end_to_end.cpp
  ${PROJECT_SOURCE_DIR}/tests/integration/export-contracts/test_contracts_real_providers.cpp
  ${PROJECT_SOURCE_DIR}/tests/integration/export-contracts/test_export_service.cpp
  ${PROJECT_SOURCE_DIR}/tests/integration/export-contracts/test_dither_policy.cpp
  ${PROJECT_SOURCE_DIR}/tests/integration/export-contracts/test_save_and_add.cpp)
target_link_libraries(sv_tests_integration_export_contracts PRIVATE
  sv_synthetic sv_export_app sv_export sv_virtual sv_editor sv_render sv_recipe sv_ml sv_library sv_search sv_db sv_audio_io sv_platform sv_core
  Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_integration_export_contracts PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_integration_export_contracts PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/unit" "${PROJECT_SOURCE_DIR}/tests/streams/export" "${PROJECT_SOURCE_DIR}/tests/integration/export-contracts")
# F's independent validator (prototypes/export/validate_export.py) runs under the configured Python; without
# one the end-to-end test says so (WARN) and the other checks still run.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  target_compile_definitions(sv_tests_integration_export_contracts PRIVATE SV_PYTHON3="${Python3_EXECUTABLE}")
else()
  target_compile_definitions(sv_tests_integration_export_contracts PRIVATE SV_PYTHON3="")
endif()
catch_discover_tests(sv_tests_integration_export_contracts DISCOVERY_MODE PRE_TEST TEST_PREFIX "integration: " PROPERTIES TIMEOUT 600)
