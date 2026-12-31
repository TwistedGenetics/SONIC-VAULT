# SONIC-VAULT application: JUCE 8 shell + the Concept 2 "Modular" interface (ADR-0001, ADR-0008).
juce_add_gui_app(SonicVaultApp
  PRODUCT_NAME "${SV_EXECUTABLE_NAME}"
  COMPANY_NAME "${SV_COMPANY_NAME}"
  BUNDLE_ID "${SV_BUNDLE_ID}"
  VERSION "${PROJECT_VERSION}"
  ICON_BIG "${PROJECT_SOURCE_DIR}/resources/icon/icon-1024.png"
  MICROPHONE_PERMISSION_ENABLED FALSE
  DOCUMENT_BROWSER_ENABLED FALSE)

target_sources(SonicVaultApp PRIVATE
  Main.cpp gui/Theme.cpp gui/LookAndFeel.cpp gui/Widgets.cpp gui/AppModel.cpp gui/Panels.cpp gui/Inspector.cpp gui/MainComponent.cpp gui/Evidence.cpp gui/Settings.cpp gui/LibraryHealth.cpp gui/HealthWindow.cpp gui/StallMonitor.cpp gui/Organisation.cpp gui/OrgNodes.cpp gui/GroupsPanel.cpp gui/CollectionsBar.cpp gui/ListPath.cpp gui/ListsSelfTest.cpp gui/GroupsSelfTest.cpp
  gui/EditorHost.cpp gui/EditorBreak.cpp gui/BreakPanel.cpp gui/BreakOutSheet.cpp gui/BreakControls.cpp gui/BreakSelfTest.cpp gui/EditorSaveAndAdd.cpp gui/SelfTestWindow.cpp gui/SaveAndAddSelfTest.cpp gui/EditorEntrySelfTest.cpp gui/SavedStateSelfTest.cpp gui/StorageInfo.cpp gui/SourceWatch.cpp gui/EditorFixesSelfTest.cpp gui/LoudnessSelfTest.cpp gui/EditorAudioExport.cpp gui/ExportSheets.cpp gui/SearchCombo.cpp gui/MeasurePanel.cpp gui/LibraryDrop.cpp gui/PackDropSelfTest.cpp
  gui/SimilarPanel.cpp gui/SimilaritySelfTest.cpp gui/DuplicateReviewWindow.cpp)   # Stream E (D-51): the Similar tab and its self-test; Stream F: export sheets
if(APPLE)
  target_sources(SonicVaultApp PRIVATE gui/MacSystem.mm)
else()
  target_sources(SonicVaultApp PRIVATE gui/SystemPortable.cpp)
endif()

include("${PROJECT_SOURCE_DIR}/modules/sv_breaks/module.cmake")   # D-74: not in the lead's list of modules

# The commit the app was configured from, shown in the evidence report (with "-modified" when the
# working tree had uncommitted changes at configure time).
execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                OUTPUT_VARIABLE SV_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE sv_git_rc)
if(NOT sv_git_rc EQUAL 0 OR SV_GIT_COMMIT STREQUAL "")
  set(SV_GIT_COMMIT "unknown")
else()
  execute_process(COMMAND git status --porcelain --untracked-files=no WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                  OUTPUT_VARIABLE sv_git_dirty OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT sv_git_dirty STREQUAL "")
    string(APPEND SV_GIT_COMMIT "-modified")
  endif()
endif()

# Re-run configure whenever HEAD moves, so an existing build directory never reports an older
# commit than the one it was built from (round 4 installation blocker; CI configures from scratch).
execute_process(COMMAND git rev-parse --absolute-git-dir WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                OUTPUT_VARIABLE sv_git_dir OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE sv_git_dir_rc)
execute_process(COMMAND git symbolic-ref -q HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                OUTPUT_VARIABLE sv_git_ref OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(sv_git_dir_rc EQUAL 0 AND EXISTS "${sv_git_dir}/HEAD")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sv_git_dir}/HEAD")
  if(sv_git_ref AND EXISTS "${sv_git_dir}/${sv_git_ref}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sv_git_dir}/${sv_git_ref}")
  endif()
  if(EXISTS "${sv_git_dir}/packed-refs")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sv_git_dir}/packed-refs")
  endif()
endif()

target_compile_definitions(SonicVaultApp PRIVATE
  SV_GIT_COMMIT="${SV_GIT_COMMIT}"
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0
  JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_MODAL_LOOPS_PERMITTED=0
  JUCE_USE_MP3AUDIOFORMAT=0 JUCE_USE_LAME_AUDIO_FORMAT=0
  SV_PRODUCT_NAME="${SV_PRODUCT_NAME}" SV_VERSION="${PROJECT_VERSION}" SV_BUILD_NAME="${SV_BUILD_NAME}")

if(SV_LINUX_DEV_GUI)
  # Developer builds on Linux machines without the optional X11 extension headers or ALSA.
  target_compile_definitions(SonicVaultApp PRIVATE JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0
                             JUCE_USE_XRENDER=0 JUCE_USE_XSHM=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()

# ADR-0041: the saved-state self-test saves a recipe of schema 1.1 in a library of its own. Only for a local test build; never for a build that anybody gets.
option(SV_SCHEMA11_SELFTEST "Self-test build: recipe 1.1 may be written by the saved-state self-test" OFF)
if(SV_SCHEMA11_SELFTEST)
  set_source_files_properties(gui/SavedStateSelfTest.cpp PROPERTIES COMPILE_DEFINITIONS SV_SCHEMA11_SELFTEST)
endif()

target_link_libraries(SonicVaultApp PRIVATE
  sv_synthetic sv_core sv_db sv_audio_io sv_analysis sv_platform sv_library sv_search sv_engine sv_waveform sv_virtual
  sv_editor sv_editor_gui sv_export_app sv_breaks_app
  sv_similarity_service sv_similarity
  juce::juce_gui_basics juce::juce_audio_devices juce::juce_audio_utils
  juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# SV-R01: our own sources (not JUCE's) treat use of an API newer than macOS 13 as an error.
if(APPLE)
  set_source_files_properties(Main.cpp gui/Theme.cpp gui/LookAndFeel.cpp gui/Widgets.cpp gui/AppModel.cpp gui/Panels.cpp
    gui/Inspector.cpp gui/MainComponent.cpp gui/ListPath.cpp gui/Evidence.cpp gui/Settings.cpp gui/LibraryHealth.cpp gui/HealthWindow.cpp gui/StallMonitor.cpp
    gui/EditorHost.cpp gui/EditorBreak.cpp gui/BreakPanel.cpp gui/BreakOutSheet.cpp gui/BreakControls.cpp gui/BreakSelfTest.cpp gui/EditorSaveAndAdd.cpp gui/SelfTestWindow.cpp gui/SaveAndAddSelfTest.cpp gui/EditorEntrySelfTest.cpp gui/SavedStateSelfTest.cpp gui/StorageInfo.cpp gui/SourceWatch.cpp gui/EditorFixesSelfTest.cpp gui/LoudnessSelfTest.cpp gui/EditorAudioExport.cpp gui/SearchCombo.cpp gui/MeasurePanel.cpp
    gui/Organisation.cpp gui/ExportSheets.cpp gui/LibraryDrop.cpp gui/PackDropSelfTest.cpp
    gui/SimilarPanel.cpp gui/SimilaritySelfTest.cpp gui/DuplicateReviewWindow.cpp
    PROPERTIES COMPILE_OPTIONS "-Werror=unguarded-availability-new")
endif()

file(GLOB SV_ICON_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/design/icons/*.svg")
sv_embed_files(SonicVaultApp gui
  "${PROJECT_SOURCE_DIR}/design/tokens/modular-dark.json"
  "${PROJECT_SOURCE_DIR}/resources/fonts/DMSans-Regular.ttf"
  "${PROJECT_SOURCE_DIR}/resources/fonts/DMSans-Medium.ttf"
  "${PROJECT_SOURCE_DIR}/resources/fonts/DMSans-SemiBold.ttf"
  "${PROJECT_SOURCE_DIR}/resources/fonts/DMSans-Bold.ttf"
  ${SV_ICON_FILES})
