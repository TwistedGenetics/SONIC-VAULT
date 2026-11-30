# Pinned third-party dependencies (D-01). Every entry is also listed in docs/registers/dependency-register.md
# and docs/registers/licence-register.md. Pins are full commit hashes; the tag is a comment for humans.
#
# Offline / local development: point FetchContent at existing checkouts, e.g. in CMakeUserPresets.json:
#   "FETCHCONTENT_SOURCE_DIR_JUCE": "/path/to/JUCE"
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# Helper: fetch sources only (we compile what we need in third_party/CMakeLists.txt).
macro(sv_fetch_sources name repo commit)
  FetchContent_Declare(${name} GIT_REPOSITORY ${repo} GIT_TAG ${commit} GIT_SHALLOW FALSE
                       SOURCE_SUBDIR _sv_no_cmake_)
  FetchContent_MakeAvailable(${name})
endmacro()

# xxHash 0.8.3 — BSD-2-Clause
sv_fetch_sources(xxhash      https://github.com/Cyan4973/xxHash.git          e626a72bc2321cd320e953a0ccf1584cad60f363)
# dr_libs (dr_wav 0.14.7, dr_flac 0.13.5, dr_mp3) — public domain or MIT-0
sv_fetch_sources(drlibs      https://github.com/mackron/dr_libs.git          dfbebc36e7a17a0f9511798c1bd77d96f0e74413)
# stb (stb_vorbis 1.25) — public domain or MIT
sv_fetch_sources(stb         https://github.com/nothings/stb.git             6b5799bae8a1fe3792691ef4b72ae26434c3e799)
# libebur128 1.2.6 — MIT
sv_fetch_sources(libebur128  https://github.com/jiixyj/libebur128.git        67b33abe1558160ed76ada1322329b0e9e058b02)
# r8brain-free-src 7.7 — MIT
sv_fetch_sources(r8brain     https://github.com/avaneev/r8brain-free-src.git 5792291ad66b04e87fd61a3d92606214632c6cfc)

# SQLite amalgamation 3.50.4 — public domain. Needs >= 3.43 (FTS5 contentless_delete).
# SHA-256 recorded from the first CI download (2026-11-30, run 46469996238).
if(NOT SV_USE_SYSTEM_SQLITE)
  FetchContent_Declare(sqlite
    URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
    URL_HASH SHA256=1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _sv_no_cmake_)
  FetchContent_MakeAvailable(sqlite)
endif()

if(SV_BUILD_TESTS)
  # Catch2 3.8.1 — BSL-1.0
  FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git
                       GIT_TAG 2b60af89e23d28eefc081bc930831ee9d45ea58b GIT_SHALLOW FALSE)
  FetchContent_MakeAvailable(Catch2)
endif()

if(SV_BUILD_APP)
  # JUCE 8.0.15 — JUCE 8 Starter licence (D-02) / AGPLv3
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 91ad83ae34a81e0833b1a2b0866f54846370ae53 GIT_SHALLOW FALSE)
  FetchContent_MakeAvailable(JUCE)
endif()
