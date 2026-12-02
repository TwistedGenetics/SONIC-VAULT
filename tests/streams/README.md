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

ctest hides the output of a passing test. If a stream needs a test's output in the CI log on every platform (for example a per-case table of golden render hashes with the platform), it does two things:

1. **Tag the test.** Add `[print-on-pass]` to the `TEST_CASE` tags.
2. **Turn tags into labels.** In the stream's own `tests/streams/<stream>.cmake`, add `ADD_TAGS_AS_LABELS` to its `catch_discover_tests(...)` call. Every Catch2 tag then becomes a ctest label:

```cmake
catch_discover_tests(sv_tests_editor DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 600 ADD_TAGS_AS_LABELS)
```

Do **not** use `set_tests_properties("<test name>" PROPERTIES LABELS ...)`. Tests discovered with `DISCOVERY_MODE PRE_TEST` do not exist when CMake configures, so configure stops with "Can not find test to add properties to". Stream A found and checked this.

**What CI does with it.** After the Test step, the macOS, Windows and Linux jobs of `build.yml` run `ctest -L print-on-pass -V`.
- That step only prints and never fails the job; a failing labelled test is already reported by the Test step.
- Keep the output short.
- Never print library paths, file names or metadata from the owner's collection.

## Sanitizer reports

In the Linux sanitizer jobs, a step after the tests reads every test's full output, passing or not. The Test step copies ctest's `Testing/Temporary/LastTest.log` before any later ctest run overwrites it. Then:
- A UBSan report in Sonic Vault code fails the job.
- A report in third-party code under `_deps/` is listed with a warning, and recorded in the known issues (KI-71).
- An ASan or LeakSanitizer report fails the job wherever it is.

Locally, run a test binary directly with `UBSAN_OPTIONS=halt_on_error=1` to stop at the first report. Avoid `print_stacktrace=1` for the timing tests: symbolising a stack trace inside a database write makes them miss their limits.
