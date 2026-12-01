# sv_editor (Stream C): the editing session (selection, markers, loops, zero-crossing snapping, edit
# history with undo and redo, edits mapped to recipe stages) and the audition adapter for processed
# samples. No GUI code: the editor's interface lives in app/ and only calls this.
sv_module(sv_editor
  SOURCES sv_editor/src/EditSession.cpp sv_editor/src/Audition.cpp
  DEPS sv_core sv_recipe sv_dsp sv_render sv_engine)
