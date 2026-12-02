# Stream C (editor) tests: sv_recipe, sv_render, sv_dsp, sv_editor. See tests/streams/README.md.
set(SV_EDITOR_TEST_SOURCES
  ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/editor/test_recipe.cpp)
foreach(sv_editor_optional test_dsp test_render test_editor_session test_slicing test_processing test_measure test_stretch_eval test_golden test_resampling)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
    list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
  endif()
endforeach()
add_executable(sv_tests_editor ${SV_EDITOR_TEST_SOURCES})
set(SV_EDITOR_TEST_LIBS sv_recipe sv_core)
foreach(sv_editor_lib sv_dsp sv_render sv_editor)
  if(TARGET ${sv_editor_lib})
    list(APPEND SV_EDITOR_TEST_LIBS ${sv_editor_lib})
  endif()
endforeach()
# sv_platform: tests/unit/TestSupport.h includes sv/platform/Platform.h since SV-R44 (develop 6253a90).
target_link_libraries(sv_tests_editor PRIVATE ${SV_EDITOR_TEST_LIBS} sv_audio_io sv_engine sv_platform sv_tp_ebur128 Catch2::Catch2 sv_build_flags)
target_compile_definitions(sv_tests_editor PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(sv_tests_editor PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/editor")
target_compile_options(sv_tests_editor PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
# The golden render test is discovered separately so it can carry the label print-on-pass: CI prints its
# per-platform hash table even when it passes (tests/streams/README.md). Test names are discovered when
# ctest runs (PRE_TEST), so the label is set here rather than with set_tests_properties.
catch_discover_tests(sv_tests_editor DISCOVERY_MODE PRE_TEST TEST_SPEC "~[golden]" TEST_PREFIX "editor: " PROPERTIES TIMEOUT 600)
catch_discover_tests(sv_tests_editor DISCOVERY_MODE PRE_TEST TEST_SPEC "[golden]" TEST_PREFIX "editor: " PROPERTIES TIMEOUT 600 LABELS print-on-pass)
