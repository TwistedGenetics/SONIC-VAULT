# Headless libraries. Dependency rule (I-14): nothing here depends on JUCE or on the GUI; each module
# links only the modules listed. sv_gui (JUCE) lives with the app.

function(sv_module name)
  cmake_parse_arguments(M "" "" "SOURCES;DEPS;PRIVATE_DEPS" ${ARGN})
  add_library(${name} STATIC ${M_SOURCES})
  target_include_directories(${name} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/${name}/include")
  target_link_libraries(${name} PUBLIC ${M_DEPS} PRIVATE ${M_PRIVATE_DEPS} sv_build_flags)
  set_target_properties(${name} PROPERTIES FOLDER modules)
endfunction()

sv_module(sv_core
  SOURCES sv_core/src/Hash.cpp sv_core/src/Json.cpp sv_core/src/Util.cpp sv_core/src/Realtime.cpp
          sv_core/src/Log.cpp sv_core/src/ThreadPool.cpp
  PRIVATE_DEPS sv_tp_xxhash)
find_package(Threads REQUIRED)
target_link_libraries(sv_core PUBLIC Threads::Threads)

# Integration contracts C1-C7 (lead, D-29; docs/architecture/INTEGRATION-CONTRACTS.md): header-only
# interfaces and constants shared between streams. Depends on sv_core only (Result, sha256Hex); no
# third-party code, no database, no GUI.
add_library(sv_contracts INTERFACE)
target_include_directories(sv_contracts INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/sv_contracts/include")
target_link_libraries(sv_contracts INTERFACE sv_core)

sv_module(sv_db
  SOURCES sv_db/src/Database.cpp sv_db/src/Migrations.cpp sv_db/src/SliceLinks.cpp
  DEPS sv_core
  PRIVATE_DEPS sv_tp_sqlite sv_recipe)   # sv_recipe: whether a slice's stored recipe reads (ADR-0041); it needs sv_core only
sv_embed_files(sv_db schema
  "${PROJECT_SOURCE_DIR}/schema/sonic_vault.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0002_groups_and_icons.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0003_content_type_and_library_management.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0004_analysis_stages.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0005_user_resets_and_acknowledgements.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0006_pitch_class_and_storage_kind.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0007_discovery_record.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0008_library_links.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0009_organisation.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0010_ml_registry_and_provenance.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0011_near_duplicates.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0012_render_cache.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0013_slice_markers.sql"
  "${PROJECT_SOURCE_DIR}/schema/migrations/0014_audio_hash_successions.sql"
  "${PROJECT_SOURCE_DIR}/schema/taxonomy.json")

set(SV_AUDIO_IO_SOURCES sv_audio_io/src/Readers.cpp sv_audio_io/src/Peaks.cpp sv_audio_io/src/PcmReader.cpp)
if(APPLE)
  list(APPEND SV_AUDIO_IO_SOURCES sv_audio_io/src/AppleReader.cpp)
endif()
sv_module(sv_audio_io
  SOURCES ${SV_AUDIO_IO_SOURCES}
  DEPS sv_core sv_contracts
  PRIVATE_DEPS sv_tp_decoders)
if(APPLE)
  target_link_libraries(sv_audio_io PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
endif()

sv_module(sv_analysis
  SOURCES sv_analysis/src/Analyser.cpp sv_analysis/src/Pitch.cpp
  DEPS sv_core
  PRIVATE_DEPS sv_tp_ebur128)

set(SV_PLATFORM_SOURCES sv_platform/src/PlatformPortable.cpp)
if(APPLE)
  list(APPEND SV_PLATFORM_SOURCES sv_platform/mac/PlatformMac.cpp)
endif()
sv_module(sv_platform SOURCES ${SV_PLATFORM_SOURCES} DEPS sv_core)
target_compile_definitions(sv_platform PRIVATE SV_DATA_FOLDER_NAME="${SV_DATA_FOLDER_NAME}")
if(APPLE)
  target_link_libraries(sv_platform PRIVATE "-framework CoreFoundation" "-framework CoreServices" "-framework DiskArbitration" "-framework IOKit")
endif()

sv_module(sv_library
  SOURCES sv_library/src/NameParser.cpp sv_library/src/ContentType.cpp sv_library/src/Stages.cpp sv_library/src/Libraries.cpp sv_library/src/AddFolders.cpp sv_library/src/Resolve.cpp
          sv_library/src/Discovery.cpp sv_library/src/SamplePaths.cpp
          sv_library/src/Scanner.cpp sv_library/src/Health.cpp sv_library/src/Changes.cpp sv_library/src/Edits.cpp
  DEPS sv_core sv_db sv_audio_io sv_analysis sv_platform)

sv_module(sv_search SOURCES sv_search/src/Search.cpp sv_search/src/TypedQuery.cpp sv_search/src/InterfaceCounts.cpp DEPS sv_core sv_db sv_library)

# Multiresolution waveforms (SV-R32, SV-R37): levels, the on-demand service and its bounded caches.
sv_module(sv_waveform SOURCES sv_waveform/src/Levels.cpp sv_waveform/src/Service.cpp DEPS sv_core sv_db sv_audio_io)

sv_module(sv_engine SOURCES sv_engine/src/Audition.cpp sv_engine/src/ClipLoader.cpp
  DEPS sv_core sv_audio_io PRIVATE_DEPS sv_tp_r8brain)

# Parallel streams (D-29): each stream's module describes itself in modules/<name>/module.cmake, so no
# stream edits this file. The lead owns this list; a new module name is added here by the lead.
foreach(sv_stream_module sv_virtual sv_recipe sv_render sv_editor sv_dsp sv_ml sv_similarity sv_export)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${sv_stream_module}/module.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/${sv_stream_module}/module.cmake")
  endif()
endforeach()
