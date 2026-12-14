# Tests for pf2scribe, built with -DSCRIBE_BUILD_TESTS=ON and run with ctest.
find_package(Qt6 REQUIRED COMPONENTS Test)

add_subdirectory(ParserTests)
add_subdirectory(VimTests)
add_subdirectory(AppTests)
add_subdirectory(WidgetTests)
add_subdirectory(RenderTests)
add_subdirectory(RenderHashes)
