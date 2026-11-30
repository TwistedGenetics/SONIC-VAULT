add_library(sv_build_flags INTERFACE)
if(MSVC)
  target_compile_options(sv_build_flags INTERFACE /W4 /permissive- /utf-8 /Zc:__cplusplus /wd4100)
  target_compile_definitions(sv_build_flags INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(sv_build_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wno-unused-parameter
                         $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>)
endif()
if(APPLE)
  # SV-R01 / D-05: any API newer than the macOS 13 deployment target is a build error, not a warning.
  target_compile_options(sv_build_flags INTERFACE -Werror=unguarded-availability-new)
endif()

# No fast-math anywhere: measurements and renders must be reproducible (doc 11).
if(SV_SANITIZE AND NOT MSVC)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
if(SV_TSAN AND NOT MSVC)
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()
