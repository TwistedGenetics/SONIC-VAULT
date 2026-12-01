# Stream tests

Each parallel stream (docs/parallel/PLAN.md) owns `tests/streams/<stream>.cmake` and the sources in
`tests/streams/<stream>/`. The `.cmake` file defines the stream's own Catch2 executable and registers it
with `catch_discover_tests`, for example:

```cmake
add_executable(sv_tests_organisation ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/organisation/test_organisation.cpp)
target_link_libraries(sv_tests_organisation PRIVATE sv_virtual sv_synthetic Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_organisation PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_organisation PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit")
catch_discover_tests(sv_tests_organisation DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600)
```

Stream names: `organisation` (B), `editor` (C), `ai-dsp` (D), `similarity` (E), `export` (F).
