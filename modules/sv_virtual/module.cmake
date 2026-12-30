# Stream B (library organisation): the headless organisation model, contract C3 (CollectionStore) and
# C7 (organisation backup), and the slice markers and slices of D-40 (ADR-0031; Slices.h). sv_recipe is
# linked for the recipe type the editor passes; sv_editor is not (the editor calls sv_virtual).
# Included by modules/CMakeLists.txt (D-29 hook); this file belongs to Stream B.
sv_module(sv_virtual
  SOURCES sv_virtual/src/Common.cpp sv_virtual/src/SortKey.cpp sv_virtual/src/ChangeSet.cpp
          sv_virtual/src/Organiser.cpp sv_virtual/src/Store.cpp sv_virtual/src/Png.cpp sv_virtual/src/Icons.cpp
          sv_virtual/src/Backup.cpp sv_virtual/src/Internal.cpp sv_virtual/src/Zip.cpp
          sv_virtual/src/Collection.cpp sv_virtual/src/UndoSession.cpp sv_virtual/src/UndoneSlices.cpp sv_virtual/src/Showcase.cpp
          sv_virtual/src/OrganisationWorker.cpp sv_virtual/src/Slices.cpp sv_virtual/src/VirtualSamples.cpp
          sv_virtual/src/Destinations.cpp
  DEPS sv_core sv_contracts sv_db sv_search sv_library sv_recipe
  PRIVATE_DEPS sv_export)      # its Unicode tables, for the search of destinations; sv_export needs only sv_core and sv_contracts

# Stream B's new files in sv_search (module ownership register: modules/sv_search/src/Smart*): stored
# query definitions for smart folders and saved searches. Added to the existing sv_search target here so
# the lead-owned modules/CMakeLists.txt does not change; the lead may move this line there at integration.
target_sources(sv_search PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/sv_search/src/SmartQuery.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/sv_search/src/SmartEvaluator.cpp")
