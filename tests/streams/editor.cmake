# Stream C (editor) tests: sv_recipe, sv_render, sv_dsp, sv_editor. See tests/streams/README.md.
set(SV_EDITOR_TEST_SOURCES
  ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/editor/test_recipe.cpp)
foreach(sv_editor_optional test_dsp test_render test_editor_session test_slicing test_processing test_measure test_stretch_eval test_golden test_resampling test_convert test_loudness test_effects)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
    list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
  endif()
endforeach()
list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/test_rehearsal_conformance.cpp")   # REHEARSAL ONLY, not committed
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
# Catch2 tags become ctest labels: the golden render test is tagged [print-on-pass], so CI prints its
# per-platform hash table even when it passes (tests/streams/README.md). PRE_TEST discovery names the
# tests only when ctest runs, so a set_tests_properties by name would stop the configure step.
catch_discover_tests(sv_tests_editor DISCOVERY_MODE PRE_TEST ADD_TAGS_AS_LABELS TEST_PREFIX "editor: " PROPERTIES TIMEOUT 600)

# The editor's GUI component gallery and checks (D-34): only where JUCE is built (SV_BUILD_APP=ON).
# sv_editor_gui_gallery renders each shared component at the size and with the data of the approved
# mockups (1x and 2x) for the side-by-side comparisons, and runs the components' functional checks.
if(TARGET sv_editor_gui)
  juce_add_console_app(sv_editor_gui_gallery PRODUCT_NAME "sv_editor_gui_gallery")
  target_sources(sv_editor_gui_gallery PRIVATE ${CMAKE_CURRENT_LIST_DIR}/editor/gui/gallery.cpp)
  target_compile_definitions(sv_editor_gui_gallery PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  if(SV_LINUX_DEV_GUI)
    target_compile_definitions(sv_editor_gui_gallery PRIVATE JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XRENDER=0 JUCE_USE_XSHM=0)
  endif()
  target_link_libraries(sv_editor_gui_gallery PRIVATE sv_editor_gui sv_audio_io juce::juce_recommended_config_flags)
endif()
