# Third-party code compiled into small static targets. Sources come from the pinned checkouts in
# cmake/SvDependencies.cmake; only thin implementation units live here. No third-party code is modified.

add_library(sv_tp_xxhash INTERFACE)
target_include_directories(sv_tp_xxhash SYSTEM INTERFACE "${xxhash_SOURCE_DIR}")

add_library(sv_tp_r8brain INTERFACE)
target_include_directories(sv_tp_r8brain SYSTEM INTERFACE "${r8brain_SOURCE_DIR}")
# ADR-0045 (SV-ENG-053): header code, so the linker keeps ONE copy of each function, whichever file comes first. Every file that includes it must
# therefore be compiled alike: no fused multiply-add. The rule is here, so that no consumer can forget it. /fp:precise is Visual Studio's default.
target_compile_options(sv_tp_r8brain INTERFACE $<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>)

add_library(sv_tp_decoders STATIC src/dr_libs_impl.c src/stb_vorbis_impl.c)
target_include_directories(sv_tp_decoders SYSTEM PUBLIC "${drlibs_SOURCE_DIR}" "${stb_SOURCE_DIR}")
if(NOT MSVC)
  target_compile_options(sv_tp_decoders PRIVATE -w)
endif()

add_library(sv_tp_ebur128 STATIC "${libebur128_SOURCE_DIR}/ebur128/ebur128.c")
target_include_directories(sv_tp_ebur128 SYSTEM PUBLIC "${libebur128_SOURCE_DIR}/ebur128")
if(MSVC)
  target_include_directories(sv_tp_ebur128 SYSTEM PRIVATE "${libebur128_SOURCE_DIR}/ebur128/queue")
  target_compile_definitions(sv_tp_ebur128 PRIVATE _USE_MATH_DEFINES)
else()
  target_compile_options(sv_tp_ebur128 PRIVATE -w)
endif()

if(SV_USE_SYSTEM_SQLITE)
  find_package(SQLite3 REQUIRED)
  if(SQLite3_VERSION VERSION_LESS 3.43)
    message(FATAL_ERROR "System SQLite ${SQLite3_VERSION} is older than 3.43 (FTS5 contentless_delete).")
  endif()
  add_library(sv_tp_sqlite INTERFACE)
  target_link_libraries(sv_tp_sqlite INTERFACE SQLite::SQLite3)
else()
  add_library(sv_tp_sqlite STATIC "${sqlite_SOURCE_DIR}/sqlite3.c")
  target_include_directories(sv_tp_sqlite SYSTEM PUBLIC "${sqlite_SOURCE_DIR}")
  target_compile_definitions(sv_tp_sqlite PUBLIC SQLITE_ENABLE_FTS5=1 SQLITE_THREADSAFE=1
                             SQLITE_DQS=0 SQLITE_DEFAULT_MEMSTATUS=0 SQLITE_LIKE_DOESNT_MATCH_BLOBS=1
                             SQLITE_OMIT_DEPRECATED=1 SQLITE_ENABLE_STAT4=1)
  if(NOT MSVC)
    target_compile_options(sv_tp_sqlite PRIVATE -w)
    find_package(Threads REQUIRED)
    target_link_libraries(sv_tp_sqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
  endif()
endif()
