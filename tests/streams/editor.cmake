# Stream C (editor) tests: sv_recipe, sv_render, sv_dsp, sv_editor. See tests/streams/README.md.
set(SV_EDITOR_TEST_SOURCES
  ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/editor/test_recipe.cpp)
foreach(sv_editor_optional test_dsp test_render test_editor_session test_slicing test_processing test_measure test_stretch_eval test_golden test_resampling test_convert test_loudness test_effects test_editor_controller test_render_interface test_editor_document test_editor_keyboard test_slice_detectors test_spectrogram_lanes test_editor_params test_vintage test_channels test_stretch_harness_checks test_h1_proposal_eval test_channels_more test_isolation_audit test_width_paths test_exchange_place_editor test_side_level test_fades_fit test_saved_state test_akai test_akai_ties test_filter test_transient test_effects_without_controls test_effects_tiny test_effects_exchange test_peak_report test_d73_processing test_loud_guard test_loud_originals test_slicefit test_slicefit2 test_slicefit2_b6 test_recipe_v11 test_slice_render test_slice_save test_slice_gapfade test_slice_places test_resampler_identity)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
    list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/${sv_editor_optional}.cpp")
  endif()
endforeach()
list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../dsp/akai/AkaiStretch2.cpp")   # D-70: a prototype, in the test tree only; nothing in the app links it
list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/test_integration_render_keys.cpp")   # integration branch only (INTEGRATION-TESTS.md, Rendering)
# ADR-0041: the 1.0 recipe reader, a kept copy (tools/make_compat10.py), for the tests of what a 1.0 app does with recipe 1.1
foreach(sv_compat10 Recipe RecipeRead RecipeWrite Validate NumberText StrictJson)
  list(APPEND SV_EDITOR_TEST_SOURCES "${CMAKE_CURRENT_LIST_DIR}/editor/compat10/${sv_compat10}.cpp")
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
target_include_directories(sv_tests_editor PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/editor" "${CMAKE_CURRENT_LIST_DIR}/../dsp/akai" "${PROJECT_SOURCE_DIR}/tests/dsp")
target_compile_options(sv_tests_editor PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
# Catch2 tags become ctest labels: the golden render test is tagged [print-on-pass], so CI prints its
# per-platform hash table even when it passes (tests/streams/README.md). PRE_TEST discovery names the
# tests only when ctest runs, so a set_tests_properties by name would stop the configure step.
catch_discover_tests(sv_tests_editor DISCOVERY_MODE PRE_TEST ADD_TAGS_AS_LABELS TEST_PREFIX "editor: " PROPERTIES TIMEOUT 600)
# S-5 research (D-51): the preregistered tg.eval.pghi/1 (S5-EVALUATION-PLAN.md section 9), evaluation only: an
# executable in the test tree, never linked into the app and not a ctest test (run by hand, once, as preregistered).
add_executable(sv_s5_pghi "${CMAKE_CURRENT_LIST_DIR}/editor/eval/s5_pghi.cpp")
target_include_directories(sv_s5_pghi PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor")
target_compile_options(sv_s5_pghi PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
target_link_libraries(sv_s5_pghi PRIVATE sv_dsp sv_tp_r8brain)
# r8brain includes <windows.h>, whose min and max macros break std::max (MSVC C2589 in CI run 49480464423)
target_compile_definitions(sv_s5_pghi PRIVATE $<$<PLATFORM_ID:Windows>:NOMINMAX>)
# T9 with tg.eval.stereo/1 (S5-EVALUATION-PLAN.md section 10.2) for the WSOLA baseline and tg.eval.pghi/1: evaluation only.
add_executable(sv_s5_stereo "${CMAKE_CURRENT_LIST_DIR}/editor/eval/s5_stereo.cpp")
target_include_directories(sv_s5_stereo PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor")
target_compile_options(sv_s5_stereo PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
target_compile_definitions(sv_s5_stereo PRIVATE $<$<PLATFORM_ID:Windows>:NOMINMAX>)
target_link_libraries(sv_s5_stereo PRIVATE sv_dsp sv_tp_r8brain)
# Isolation audit (D-51 section 6, D-52, D-53): nothing in the product turns the renderer's proposed methods on (source check).
add_test(NAME "editor: isolation audit: nothing under app/, modules/ or tools/ turns proposed (unreviewed) methods on"
         COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_proposed_methods_off.cmake)
set_tests_properties("editor: isolation audit: nothing under app/, modules/ or tools/ turns proposed (unreviewed) methods on" PROPERTIES LABELS "editor")
# ADR-0041: the shipped app cannot write recipe 1.1 (source check).
add_test(NAME "editor: recipe 1.1 is switched off in the app: no source writes it"
         COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_schema11_off.cmake)
set_tests_properties("editor: recipe 1.1 is switched off in the app: no source writes it" PROPERTIES LABELS "editor")
# B5 of tg.slicefit/1: evaluation only, by hand; the held-out seeds are run once (docs/research/editor/SLICEFIT-SPEC.md section 7).
add_executable(sv_slicefit_onsets "${CMAKE_CURRENT_LIST_DIR}/editor/eval/slicefit_onsets.cpp")
target_include_directories(sv_slicefit_onsets PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor" "${PROJECT_SOURCE_DIR}/tests/dsp")
target_compile_options(sv_slicefit_onsets PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
target_link_libraries(sv_slicefit_onsets PRIVATE sv_dsp)
# D-74: the app gives its engine a sound at four places only, each asking for a LoudGuard::Pass (source check).
add_test(NAME "editor: the app starts no sound past the question before a very loud one"
         COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_sound_doors.cmake)
set_tests_properties("editor: the app starts no sound past the question before a very loud one" PROPERTIES LABELS "editor")
# Review 03 (stream A, finding 6): the editor's host in the app starts no thread of its own (source check).
add_test(NAME "editor: the app's sample editor starts no thread of its own (background jobs the app waits for)"
         COMMAND ${CMAKE_COMMAND} -DAPP_GUI_DIR=${PROJECT_SOURCE_DIR}/app/gui -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_editor_host_threads.cmake)
set_tests_properties("editor: the app's sample editor starts no thread of its own (background jobs the app waits for)" PROPERTIES LABELS "editor")

# D-71 (Review 11, section 3): no fused multiply-add in any file of the Classic Akai path, Repitch included. CMake writes the options as it
# evaluated them for this compiler and configuration; the check also reads the real compile commands where the generator writes them.
set(sv_fp_flags "compiler=${CMAKE_CXX_COMPILER_ID} version=${CMAKE_CXX_COMPILER_VERSION} msvc=${MSVC_VERSION}\n")
foreach(sv_fp_module sv_recipe sv_dsp sv_render)
  set(sv_fp_own "")
  get_target_property(sv_fp_sources ${sv_fp_module} SOURCES)
  foreach(sv_fp_source IN LISTS sv_fp_sources)       # options set for one file come after the target's
    foreach(sv_fp_property COMPILE_OPTIONS COMPILE_FLAGS)
      get_source_file_property(sv_fp_value "${PROJECT_SOURCE_DIR}/modules/${sv_fp_source}" TARGET_DIRECTORY ${sv_fp_module} ${sv_fp_property})
      if(sv_fp_value)
        string(APPEND sv_fp_own " ${sv_fp_value}")
      endif()
    endforeach()
  endforeach()
  string(APPEND sv_fp_flags "${sv_fp_module}: ${CMAKE_CXX_FLAGS} $<$<CONFIG:Debug>:${CMAKE_CXX_FLAGS_DEBUG}>$<$<CONFIG:Release>:${CMAKE_CXX_FLAGS_RELEASE}>$<$<CONFIG:RelWithDebInfo>:${CMAKE_CXX_FLAGS_RELWITHDEBINFO}>$<$<CONFIG:MinSizeRel>:${CMAKE_CXX_FLAGS_MINSIZEREL}> $<JOIN:$<TARGET_PROPERTY:${sv_fp_module},COMPILE_OPTIONS>, >${sv_fp_own}\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/fp_flags-$<CONFIG>-$<COMPILE_LANGUAGE>.txt" CONTENT "${sv_fp_flags}" TARGET sv_dsp)
add_test(NAME "editor: no file of the Classic Akai path, Repitch included, is compiled with fused arithmetic"
         COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DFLAGS=${CMAKE_CURRENT_BINARY_DIR}/fp_flags-$<CONFIG>-CXX.txt
                 -DCOMMANDS=${CMAKE_BINARY_DIR}/compile_commands.json -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_fp_flags.cmake)
add_test(NAME "editor: the check for fused arithmetic fails when a flag is lost"
         COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/fp-flags-selftest -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_fp_flags_selftest.cmake)
set_tests_properties("editor: no file of the Classic Akai path, Repitch included, is compiled with fused arithmetic" "editor: the check for fused arithmetic fails when a flag is lost" PROPERTIES LABELS "editor;akai;print-on-pass")

# D-73 (SV-ENG-053, ADR-0045): every file that can see r8brain, in the app, the tools and the tests, is compiled without fused multiply-add.
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/r8brain_rule-$<CONFIG>-$<COMPILE_LANGUAGE>.txt"
     CONTENT "compiler=${CMAKE_CXX_COMPILER_ID} msvc=${MSVC_VERSION}\n$<JOIN:$<TARGET_PROPERTY:sv_tp_r8brain,INTERFACE_COMPILE_OPTIONS>, >\n" TARGET sv_dsp)
add_test(NAME "editor: every consumer of r8brain, app and tests, is compiled without fused arithmetic"
         COMMAND ${CMAKE_COMMAND} -DR8BRAIN=${r8brain_SOURCE_DIR} -DRULE=${CMAKE_CURRENT_BINARY_DIR}/r8brain_rule-$<CONFIG>-CXX.txt
                 -DCOMMANDS=${CMAKE_BINARY_DIR}/compile_commands.json -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_r8brain_consumers.cmake)
add_test(NAME "editor: the check of r8brain's consumers fails when one lacks the flag"
         COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/r8brain-selftest -P ${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_r8brain_consumers_selftest.cmake)
set_tests_properties("editor: every consumer of r8brain, app and tests, is compiled without fused arithmetic" "editor: the check of r8brain's consumers fails when one lacks the flag" PROPERTIES LABELS "editor;akai;print-on-pass")

# The same question put to the app's own link (Review 12): the app's sv_ libraries in the app's order, read from its CMakeLists.txt; and, where the
# app is built, to the app itself.
file(READ "${PROJECT_SOURCE_DIR}/app/CMakeLists.txt" sv_app_text)
string(REGEX MATCH "target_link_libraries\\(SonicVaultApp PRIVATE([^)]*)\\)" sv_app_link "${sv_app_text}")
string(REGEX MATCHALL "sv_[a-z_]+" sv_app_link "${CMAKE_MATCH_1}")
list(LENGTH sv_app_link sv_app_link_count)
if(sv_app_link_count LESS 10)
  message(FATAL_ERROR "The app's list of libraries was not found in app/CMakeLists.txt: ${sv_app_link}")
endif()
list(REMOVE_ITEM sv_app_link sv_editor_gui)      # windows only: it would compile JUCE again, and holds no r8brain
add_executable(sv_akai_app_link "${CMAKE_CURRENT_LIST_DIR}/../dsp/akai/app_link.cpp")
target_link_libraries(sv_akai_app_link PRIVATE ${sv_app_link} sv_dsp sv_render sv_recipe sv_build_flags)
add_executable(sv_akai_chain_app_link EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/../dsp/akai/chain_runs.cpp")      # K1 to K5 (AKAI-CHAIN-CRITERIA-1), by hand
target_link_libraries(sv_akai_chain_app_link PRIVATE ${sv_app_link} sv_dsp sv_render sv_recipe sv_build_flags)
target_compile_definitions(sv_akai_chain_app_link PRIVATE SV_APP_LINK)
target_compile_options(sv_akai_chain_app_link PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
add_executable(sv_akai_sources_app_link EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/../dsp/akai/source_runs.cpp")    # non-WAV sources, preview, scores: by hand
target_link_libraries(sv_akai_sources_app_link PRIVATE ${sv_app_link} sv_dsp sv_render sv_recipe sv_build_flags)
target_compile_options(sv_akai_sources_app_link PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
add_test(NAME "editor: akai chain, linked as the app is: Repitch in front of Revised gives the 72 recorded values"
         COMMAND sv_akai_app_link "${CMAKE_CURRENT_LIST_DIR}/editor/data")
set_tests_properties("editor: akai chain, linked as the app is: Repitch in front of Revised gives the 72 recorded values" PROPERTIES LABELS "editor;akai;golden;print-on-pass")

if(UNIX)   # the step that asks the packaged app on a Mac (tools/ci/check_akai_chain.sh): it must fail for every wrong or missing answer
  add_test(NAME "editor: akai chain: the check of the packaged app passes the right answer and fails 10 wrong ones"
           COMMAND "${CMAKE_CURRENT_LIST_DIR}/editor/tools/check_akai_chain_selftest.sh" $<TARGET_FILE:sv_akai_app_link> "${CMAKE_CURRENT_LIST_DIR}/editor/data" "${CMAKE_CURRENT_BINARY_DIR}/akai-chain-selftest")
  set_tests_properties("editor: akai chain: the check of the packaged app passes the right answer and fails 10 wrong ones" PROPERTIES LABELS "editor;akai")
endif()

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

# ---- S-5 evaluation only (lead decision of 14 December 2026, E-9). OFF by default: nothing is fetched or
# built unless -DSV_S5_CANDIDATES=ON. The candidates are fetched at pinned commits and compiled into the
# evaluation tool sv_s5_eval only; never linked into the app, a module or any shipped target. Registered as
# evaluation-only dependencies (docs/registers/dependency-register.md, licence-register.md). Choosing one
# for the product is a separate ADR and an owner decision (S5-CRITERIA.md, S5-LICENCES.md).
option(SV_S5_CANDIDATES "S-5 evaluation only: fetch Signalsmith Stretch, Signalsmith Linear and Bungee (with Eigen and PFFFT) at pinned commits and build sv_s5_eval" OFF)
if(SV_S5_CANDIDATES)
  include(FetchContent)
  # SOURCE_SUBDIR names a folder the projects do not have, so their own CMake (which fetches further
  # dependencies by tag, or needs CMake 3.30) is not run: the sources are compiled by the targets below.
  FetchContent_Declare(sv_s5_linear GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
                       GIT_TAG de55e6a50ffcf6f8f43f649692d94691c7025151 SOURCE_SUBDIR sv-not-built)                 # 0.6.4, MIT
  FetchContent_Declare(sv_s5_stretch GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
                       GIT_TAG a670068d9aeb64913331d5cc29337b19a457a7df SOURCE_SUBDIR sv-not-built)                 # 1.4.0, MIT
  FetchContent_Declare(sv_s5_bungee GIT_REPOSITORY https://github.com/bungee-audio-stretch/bungee.git
                       GIT_TAG f52feafedd8e7423982daba1a9a48f7ddfd76f85 GIT_SUBMODULES submodules/eigen submodules/pffft
                       SOURCE_SUBDIR sv-not-built)                                                                  # v2.4.43, MPL-2.0
  FetchContent_MakeAvailable(sv_s5_linear sv_s5_stretch sv_s5_bungee)
  # PFFFT as Bungee uses it (BSD-style licence), compiled without -ffast-math (this project uses no
  # fast-math anywhere; the library's own build adds it)
  add_library(sv_s5_pffft STATIC "${sv_s5_bungee_SOURCE_DIR}/submodules/pffft/pffft.c" "${sv_s5_bungee_SOURCE_DIR}/submodules/pffft/fftpack.c")
  file(GLOB sv_s5_bungee_sources "${sv_s5_bungee_SOURCE_DIR}/src/*.cpp")
  add_library(sv_s5_bungee STATIC ${sv_s5_bungee_sources})
  target_include_directories(sv_s5_bungee PUBLIC "${sv_s5_bungee_SOURCE_DIR}"
                             PRIVATE "${sv_s5_bungee_SOURCE_DIR}/submodules/eigen" "${sv_s5_bungee_SOURCE_DIR}/submodules/pffft")
  # the library's own definitions; EIGEN_MPL2_ONLY makes the build fail if any non-MPL-2.0 Eigen code is used
  target_compile_definitions(sv_s5_bungee PRIVATE BUNGEE_VISIBILITY= BUNGEE_SELF_TEST=0 eigen_assert=BUNGEE_ASSERT1
                             EIGEN_DONT_PARALLELIZE=1 EIGEN_MPL2_ONLY BUNGEE_VERSION="2.4.43")
  target_compile_options(sv_s5_bungee PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fwrapv -w>)
  target_compile_features(sv_s5_bungee PRIVATE cxx_std_20)
  target_link_libraries(sv_s5_bungee PRIVATE sv_s5_pffft)
  add_executable(sv_s5_eval "${CMAKE_CURRENT_LIST_DIR}/editor/eval/s5_candidates.cpp")
  target_include_directories(sv_s5_eval PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor" "${sv_s5_stretch_SOURCE_DIR}" "${sv_s5_linear_SOURCE_DIR}/include")
  target_compile_definitions(sv_s5_eval PRIVATE SV_S5_HAVE_SIGNALSMITH=1 SV_S5_HAVE_BUNGEE=1)
  target_compile_options(sv_s5_eval PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
  target_link_libraries(sv_s5_eval PRIVATE sv_dsp sv_s5_bungee)
  # T9 (tg.eval.stereo/1) for the candidates too: the same tool as sv_s5_stereo, with the adapters (section 11)
  add_executable(sv_s5_stereo_candidates "${CMAKE_CURRENT_LIST_DIR}/editor/eval/s5_stereo.cpp")
  target_include_directories(sv_s5_stereo_candidates PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor" "${sv_s5_stretch_SOURCE_DIR}" "${sv_s5_linear_SOURCE_DIR}/include")
  target_compile_definitions(sv_s5_stereo_candidates PRIVATE SV_S5_HAVE_SIGNALSMITH=1 SV_S5_HAVE_BUNGEE=1)
  target_compile_options(sv_s5_stereo_candidates PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
  target_link_libraries(sv_s5_stereo_candidates PRIVATE sv_dsp sv_s5_bungee sv_tp_r8brain)
  # offline speed of the four evaluated stretchers (STRETCH-COMPARISON-2026-12-22.md): evaluation only
  add_executable(sv_s5_perf "${CMAKE_CURRENT_LIST_DIR}/editor/eval/s5_perf.cpp")
  target_include_directories(sv_s5_perf PRIVATE "${CMAKE_CURRENT_LIST_DIR}/editor" "${sv_s5_stretch_SOURCE_DIR}" "${sv_s5_linear_SOURCE_DIR}/include")
  target_compile_definitions(sv_s5_perf PRIVATE SV_S5_HAVE_SIGNALSMITH=1 SV_S5_HAVE_BUNGEE=1)
  target_compile_options(sv_s5_perf PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>)
  target_link_libraries(sv_s5_perf PRIVATE sv_dsp sv_s5_bungee sv_tp_r8brain)
endif()
# Package A (D-67): the Classic Akai style port on a file, for tests/dsp/akai/measure.py. Test tool, never shipped.
add_executable(sv_akai_port ${CMAKE_CURRENT_LIST_DIR}/../dsp/akai/port.cpp)
target_link_libraries(sv_akai_port PRIVATE sv_dsp)

# Package D (D-69): the product's render as a program for tests/dsp/svf/measure.py and tests/dsp/transient/measure.py. Test tool, never shipped.
add_executable(sv_effect_tool ${CMAKE_CURRENT_LIST_DIR}/../dsp/effects/render_tool.cpp)
target_link_libraries(sv_effect_tool PRIVATE sv_render sv_recipe sv_dsp sv_core)
include("${PROJECT_SOURCE_DIR}/tests/compat11-gate/gate.cmake")   # ADR-0041: the driver of the compatibility gate, off by default
