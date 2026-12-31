# sv_breaks (stream C, D-73): the break workflow without interface: tempo from bars, grid, target tempo,
# Break Out (kit and MIDI). Specification: docs/research/editor/BREAK-WORKFLOW-SPEC.md. No JUCE, no tempo detector.
# Paths are absolute, so the file can be included from any folder.
if(NOT TARGET sv_breaks)
  add_library(sv_breaks STATIC
    "${CMAKE_CURRENT_LIST_DIR}/src/Exact.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/Tempo.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/Grid.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/Target.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/MidiFile.cpp")
  target_include_directories(sv_breaks PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
  target_link_libraries(sv_breaks PUBLIC sv_core sv_contracts PRIVATE sv_build_flags)
  set_target_properties(sv_breaks PROPERTIES FOLDER modules)

  # The bridge to the editor's session and the library's slice commands.
  add_library(sv_breaks_editor STATIC "${CMAKE_CURRENT_LIST_DIR}/src/EditorSlices.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/TimeWays.cpp")
  target_link_libraries(sv_breaks_editor PUBLIC sv_breaks sv_editor sv_virtual sv_render sv_dsp PRIVATE sv_build_flags)
  set_target_properties(sv_breaks_editor PROPERTIES FOLDER modules)

  # Break Out: the kit and MIDI files, through sv_export.
  add_library(sv_breaks_out STATIC "${CMAKE_CURRENT_LIST_DIR}/src/BreakOut.cpp")
  target_link_libraries(sv_breaks_out PUBLIC sv_breaks sv_export sv_recipe sv_render PRIVATE sv_build_flags)
  set_target_properties(sv_breaks_out PROPERTIES FOLDER modules)

  # Break Out through the app's export service (D-74), and the Break view's state without drawing.
  add_library(sv_breaks_app STATIC "${CMAKE_CURRENT_LIST_DIR}/src/BreakOutService.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/BreakView.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/BreakOutQuestion.cpp")
  target_link_libraries(sv_breaks_app PUBLIC sv_breaks_out sv_breaks_editor sv_export_app PRIVATE sv_db sv_build_flags)
  set_target_properties(sv_breaks_app PROPERTIES FOLDER modules)
endif()
