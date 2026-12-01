# Stream D (ai-dsp) tests: contract C2 and the sv_ml interfaces. Included by tests/CMakeLists.txt (D-29 hook).
# The Python prototypes in prototypes/ai-dsp are run by the stream CI job with unittest, not by ctest.
add_executable(sv_tests_ai_dsp ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/ai-dsp/test_embedding_contract.cpp)
target_link_libraries(sv_tests_ai_dsp PRIVATE sv_ml sv_core Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_ai_dsp PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_ai_dsp PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
catch_discover_tests(sv_tests_ai_dsp DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600)
