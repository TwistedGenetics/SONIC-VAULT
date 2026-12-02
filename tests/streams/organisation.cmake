# Stream B (library organisation) tests: tests/streams/organisation/. Built as sv_tests_organisation.
if(TARGET sv_virtual)
  add_executable(sv_tests_organisation ${PROJECT_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_sortkey.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_organiser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_png.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_backup.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_collection.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_schema.cpp
    ${CMAKE_CURRENT_LIST_DIR}/organisation/test_audio_safety.cpp)
  target_link_libraries(sv_tests_organisation PRIVATE sv_virtual sv_search sv_library sv_db sv_core sv_synthetic Catch2::Catch2 sv_build_flags)
  target_compile_definitions(sv_tests_organisation PRIVATE SV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_include_directories(sv_tests_organisation PRIVATE "${PROJECT_SOURCE_DIR}/tests/unit" "${CMAKE_CURRENT_LIST_DIR}/organisation")
  catch_discover_tests(sv_tests_organisation DISCOVERY_MODE PRE_TEST TEST_PREFIX "organisation: " PROPERTIES TIMEOUT 600)
endif()
