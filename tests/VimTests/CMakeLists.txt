# Vim mode tests. Each runs offscreen, with HOME and XDG_CONFIG_HOME pointing
# into the build directory, so they never read the user's vimrc or touch
# their settings.
set(VIM_TEST_ENV
    "QT_QPA_PLATFORM=offscreen"
    "HOME=${CMAKE_CURRENT_BINARY_DIR}/home"
    "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config")

# The engine on a plain text field: the cases in engine_cases.txt (checked
# against real Vim) and key presses.
add_executable(VimEngineTests VimEngineTests.cpp)
target_link_libraries(VimEngineTests PRIVATE pf2scribe_core Qt6::Test)
target_compile_definitions(VimEngineTests PRIVATE
    VIM_CASES_FILE="${CMAKE_CURRENT_SOURCE_DIR}/engine_cases.txt")
add_test(NAME VimEngineTests COMMAND VimEngineTests)

# Vim mode in the application's editor: the right-click menu and the Edit
# menu.
add_executable(VimEditorTests VimEditorTests.cpp)
target_link_libraries(VimEditorTests PRIVATE pf2scribe_core Qt6::Test)
add_test(NAME VimEditorTests COMMAND VimEditorTests)

set_tests_properties(VimEngineTests VimEditorTests PROPERTIES
    ENVIRONMENT "${VIM_TEST_ENV}"
    TIMEOUT 120)
