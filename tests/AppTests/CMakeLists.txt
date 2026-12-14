# The application's windows and menus, one test program per feature. Each
# runs offscreen with HOME and XDG_CONFIG_HOME in the build directory, so
# the user's settings and vimrc are never touched.
foreach(suite EditMenuTests FindBarTests ThemesMenuTests PanelTests SettingsMigrationTests
              RenderSchedulingTests PreviewFindBarTests FileDialogFlowTests)
    add_executable(${suite} ${suite}.cpp AppTestHelpers.h)
    target_link_libraries(${suite} PRIVATE pf2scribe_core Qt6::Test)
    add_test(NAME ${suite} COMMAND ${suite})
    set_tests_properties(${suite} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home-${suite};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-${suite}"
        TIMEOUT 120)
endforeach()

# The contents panel and the exports, with samples/showcase.md. Reads the
# exported bookmarks back with QtPdf when it's installed.
find_package(Qt6 OPTIONAL_COMPONENTS Pdf)
add_executable(ContentsPanelTests ContentsPanelTests.cpp AppTestHelpers.h)
target_link_libraries(ContentsPanelTests PRIVATE pf2scribe_core Qt6::Test)
target_compile_definitions(ContentsPanelTests PRIVATE
    SHOWCASE_FILE="${CMAKE_SOURCE_DIR}/samples/showcase.md")
if(Qt6Pdf_FOUND)
    target_link_libraries(ContentsPanelTests PRIVATE Qt6::Pdf)
    target_compile_definitions(ContentsPanelTests PRIVATE SCRIBE_TEST_HAVE_QTPDF)
endif()
add_test(NAME ContentsPanelTests COMMAND ContentsPanelTests)
set_tests_properties(ContentsPanelTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home-ContentsPanelTests;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-ContentsPanelTests"
    TIMEOUT 120)
