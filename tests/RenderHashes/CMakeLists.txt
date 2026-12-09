# Page hashes for before/after checks of rendering changes: built with the
# tests, but not run by ctest (see RenderHashes.cpp and compare_renders.sh).
add_executable(RenderHashes RenderHashes.cpp)
target_link_libraries(RenderHashes PRIVATE pf2scribe_core)
