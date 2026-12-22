# Stream D (ai-dsp) tests: contract C2, the sv_ml interfaces and the C++ DSP ports (sv_analysis ml_*). Included by tests/CMakeLists.txt (D-29 hook).
# The Python prototypes in prototypes/ai-dsp are run by the stream CI job with unittest, not by ctest.
add_executable(sv_tests_ai_dsp ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_embedding_contract.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_ml_dsp.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_cost_identity.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_registry.cpp)
target_link_libraries(sv_tests_ai_dsp PRIVATE sv_ml sv_analysis sv_core Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_ai_dsp PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_ai_dsp PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
catch_discover_tests(sv_tests_ai_dsp DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600)

# Command-line runner of the C++ DSP ports for the Python parity harness (prototypes/ai-dsp/port_parity.py).
add_executable(sv_ai_dsp_cli ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/ai_dsp_cli.cpp)
target_link_libraries(sv_ai_dsp_cli PRIVATE sv_analysis sv_build_flags)

# Validation report of the C++ DSP ports against analytic fixtures (Markdown on stdout; exit 1 on any FAIL or
# ERROR). docs/research/ai-dsp/PORT-VALIDATION.md records a run.
add_executable(sv_ai_dsp_report ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/ai_dsp_report.cpp)
target_link_libraries(sv_ai_dsp_report PRIVATE sv_analysis sv_build_flags)
add_test(NAME ai_dsp_port_validation_report COMMAND sv_ai_dsp_report)
set_tests_properties(ai_dsp_port_validation_report PROPERTIES TIMEOUT 1200)

# D-51 item 1: Stream D's analysis in the integrated app as suggestions, through the real scanner and the real schema
# (every migration), on generated files (tests/unit/TestSupport.h writes them). Synthetic material only.
add_executable(sv_tests_ai_dsp_app ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_app_suggestions.cpp)
target_link_libraries(sv_tests_ai_dsp_app PRIVATE sv_synthetic sv_library sv_db sv_audio_io sv_analysis sv_platform sv_core Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_ai_dsp_app PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_ai_dsp_app PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/ai-dsp")
catch_discover_tests(sv_tests_ai_dsp_app DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600 ADD_TAGS_AS_LABELS)

# D-57 section 6: the application's export and preview renders of the deterministic fixtures, measured outside the app by
# tests/dsp/dsplab/verify.py (DSP-Lab from a separate clone, and independent references). Not a ctest test: it needs DSP-Lab.
add_executable(sv_reference_render ${PROJECT_SOURCE_DIR}/tests/dsp/dsplab/reference_render.cpp)
target_link_libraries(sv_reference_render PRIVATE sv_editor sv_render sv_recipe sv_dsp sv_engine sv_audio_io sv_core sv_build_flags)
