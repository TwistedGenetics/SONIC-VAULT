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

## Evidence printed even when a test passes

ctest hides the output of a passing test. A stream that needs its test's output in the CI log on every platform labels that test `print-on-pass` in its own `tests/streams/<stream>.cmake`, for example a per-case table of golden render hashes with the platform:

```cmake
set_tests_properties ("editor: golden render hashes: identical across platforms where the arithmetic is deterministic"
                      PROPERTIES LABELS print-on-pass)
```

After the Test step, the macOS, Windows and Linux jobs of `build.yml` run `ctest -L print-on-pass -V`. That step only prints, and never fails the job: a failing labelled test is already reported by the Test step. Keep this output short, and never print library paths, file names or metadata from the owner's collection.
