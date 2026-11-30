# svault — headless command-line tool (scan, query, health, benchmarks). Also the future DSP-Lab adapter.
# Generated test data (names and audio only), shared with the app's 100k search benchmark.
add_library(sv_synthetic STATIC Synthetic.cpp)
target_include_directories(sv_synthetic PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(sv_synthetic PUBLIC sv_core sv_db sv_library PRIVATE sv_build_flags)

add_executable(svault main.cpp)
target_link_libraries(svault PRIVATE sv_synthetic sv_core sv_db sv_audio_io sv_analysis sv_platform sv_library sv_search sv_build_flags)
target_compile_definitions(svault PRIVATE SV_PRODUCT_NAME="${SV_PRODUCT_NAME}" SV_VERSION="${PROJECT_VERSION}")
