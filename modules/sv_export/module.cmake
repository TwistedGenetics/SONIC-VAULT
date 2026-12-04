# sv_export (Stream F): pack planning, naming templates, folder and ZIP export, manifests.
# Included from modules/CMakeLists.txt (D-29 hook). Headless: links sv_core only; no new dependency.
sv_module(sv_export
  SOURCES sv_export/src/Unicode.cpp sv_export/src/NameRules.cpp sv_export/src/NamingTemplate.cpp
          sv_export/src/Planner.cpp sv_export/src/ExportFs.cpp sv_export/src/ZipWriter.cpp
          sv_export/src/Exporter.cpp sv_export/src/Profiles.cpp sv_export/src/RenderCache.cpp
          sv_export/src/Programs.cpp sv_export/src/Persistence.cpp sv_export/src/Rendering.cpp
          sv_export/src/PackQa.cpp sv_export/src/Kit.cpp sv_export/src/Preview.cpp
  DEPS sv_core sv_contracts)
# The generated Unicode tables (src/UnicodeTables.inc) are included by Unicode.cpp.
target_include_directories(sv_export PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/sv_export/src")
