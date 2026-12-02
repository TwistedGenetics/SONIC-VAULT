cmake_minimum_required(VERSION 3.25)

# Branding first: product name, bundle id and data-folder name are configuration (D-07, ADR-0007).
include(cmake/SvBranding.cmake)

# macOS 13 Ventura is the approved minimum (D-05). Never raise this silently.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version (approved: 13.0)")

project(SonicVault VERSION 0.1.0 DESCRIPTION "${SV_PRODUCT_NAME}" LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(SV_BUILD_APP          "Build the JUCE application (GUI)"                     ON)
option(SV_BUILD_TESTS        "Build unit and integration tests"                     ON)
option(SV_USE_SYSTEM_SQLITE  "Link the system SQLite (>= 3.43) instead of the pinned amalgamation" OFF)
option(SV_LINUX_DEV_GUI      "Linux developer build of the GUI without optional X11 extensions" OFF)
option(SV_SANITIZE           "Build with AddressSanitizer and UBSan"                OFF)
option(SV_TSAN               "Build with ThreadSanitizer"                           OFF)

include(cmake/SvWarnings.cmake)
include(cmake/SvEmbed.cmake)
include(cmake/SvDependencies.cmake)

add_subdirectory(third_party)
add_subdirectory(modules)
add_subdirectory(tools/svault)

if(SV_BUILD_APP)
  add_subdirectory(app)
endif()

if(SV_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
  add_subdirectory(benchmarks)
endif()
