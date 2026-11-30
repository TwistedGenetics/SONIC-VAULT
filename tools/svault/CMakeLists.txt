# svault — headless command-line tool (scan, query, health, benchmarks). Also the future DSP-Lab adapter.
add_executable(svault main.cpp Synthetic.cpp)
target_link_libraries(svault PRIVATE sv_core sv_db sv_audio_io sv_analysis sv_platform sv_library sv_search sv_build_flags)
target_compile_definitions(svault PRIVATE SV_PRODUCT_NAME="${SV_PRODUCT_NAME}" SV_VERSION="${PROJECT_VERSION}")
