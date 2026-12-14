# Hook for the Similarity integration test (tests/integration/similarity_integration.cmake): the streams glob
# in tests/CMakeLists.txt includes this file, so the integration test needs no edit of a lead-owned file.
# Remove it if the lead adds a glob for tests/integration/*.cmake.
include("${PROJECT_SOURCE_DIR}/tests/integration/similarity_integration.cmake")
