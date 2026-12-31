# The gate's driver (gate.cpp). For this branch: -DSV_COMPAT11_GATE=ON (off by default, never part of the app or of ctest). For a fallback build, run_gate.py
# appends one line to tests/CMakeLists.txt of a temporary worktree of that commit: include(<this file>) with SV_COMPAT11_GATE set.
option(SV_COMPAT11_GATE "Build the driver of the recipe 1.1 compatibility gate (ADR-0041)" OFF)
if(SV_COMPAT11_GATE)
  add_executable(sv_compat11_gate "${CMAKE_CURRENT_LIST_DIR}/gate.cpp")
  add_executable(sv_akai_gate "${CMAKE_CURRENT_LIST_DIR}/akai.cpp")      # Review 09 section 3: the Classic Akai stage in the fallback builds
  add_executable(sv_joint_gate "${CMAKE_CURRENT_LIST_DIR}/joint.cpp")    # Review 13: a library of the joint candidate in an older build
  file(STRINGS "${CMAKE_SOURCE_DIR}/modules/sv_recipe/include/sv/recipe/Recipe.h" sv_gate_new REGEX "setSlices")
  foreach(sv_gate sv_compat11_gate sv_akai_gate sv_joint_gate)
    target_link_libraries(${sv_gate} PRIVATE sv_editor sv_export sv_export_app sv_virtual sv_library sv_render sv_recipe sv_db sv_audio_io sv_core)
    if(sv_gate_new)
      target_compile_definitions(${sv_gate} PRIVATE SV_GATE_NEW=1)
    endif()
  endforeach()
endif()
