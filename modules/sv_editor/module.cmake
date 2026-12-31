# sv_editor (Stream C): the editing session (selection, markers, loops, zero-crossing snapping, edit
# history with undo and redo, edits mapped to recipe stages) and the audition adapter for processed
# samples, and the controller that applies the editor window's commands (EditorController). No GUI code:
# the window (gui/, JUCE) and its binding to the controller are the sv_editor_gui library below.
sv_module(sv_editor
  SOURCES sv_editor/src/EditSession.cpp sv_editor/src/Audition.cpp sv_editor/src/EditorController.cpp
          sv_editor/src/RecipeStore.cpp sv_editor/src/EditorDocument.cpp
          sv_editor/src/KeyboardAudition.cpp sv_editor/src/SpectrogramLanes.cpp
          sv_editor/src/SaveAndAdd.cpp sv_editor/src/SavedState.cpp
          sv_editor/src/LoudGuard.cpp sv_editor/src/LoudnessText.cpp
  DEPS sv_core sv_recipe sv_dsp sv_render sv_engine sv_db sv_audio_io sv_waveform sv_virtual sv_library)

# The editor's shared GUI components (D-34): JUCE, built only where the JUCE application is built
# (SV_BUILD_APP). An INTERFACE library, as JUCE's own modules are: the sources compile once, into the
# target that uses them (the application, or the component gallery in tests/streams/editor.cmake).
if(TARGET juce::juce_gui_basics)
  add_library(sv_editor_gui INTERFACE)
  target_sources(sv_editor_gui INTERFACE "${CMAKE_CURRENT_LIST_DIR}/gui/EditorGui.cpp" "${CMAKE_CURRENT_LIST_DIR}/gui/EditorWindowA.cpp"
                                         "${CMAKE_CURRENT_LIST_DIR}/gui/EditorBinding.cpp" "${CMAKE_CURRENT_LIST_DIR}/gui/LoudnessView.cpp" "${CMAKE_CURRENT_LIST_DIR}/gui/SaveAndAddSection.cpp")
  target_include_directories(sv_editor_gui INTERFACE "${CMAKE_CURRENT_LIST_DIR}/gui")
  target_link_libraries(sv_editor_gui INTERFACE sv_editor sv_render juce::juce_gui_basics)
endif()
