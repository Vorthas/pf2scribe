# Rendering samples/showcase.md. Run from the project root so ./fonts loads
# as it does for the app; HOME and XDG_CONFIG_HOME point into the build
# directory, so fonts installed in the user's home don't take part.
add_executable(RenderTests RenderTests.cpp)
target_link_libraries(RenderTests PRIVATE pf2scribe_core Qt6::Test)
target_compile_definitions(RenderTests PRIVATE
    SHOWCASE_FILE="${CMAKE_SOURCE_DIR}/samples/showcase.md")
add_test(NAME RenderTests COMMAND RenderTests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(RenderTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config"
    TIMEOUT 120)

# Trait badge rows, box styles, the render scheduler and writing pages (PDF,
# image): self-contained
# documents, checked for what
# holds whatever the fonts (positions relative to each other, colours).
foreach(suite TraitRowTests BoxStyleTests RenderSchedulerTests PageOutputTests)
    add_executable(${suite} ${suite}.cpp RenderTestHelpers.h)
    target_link_libraries(${suite} PRIVATE pf2scribe_core Qt6::Test)
    add_test(NAME ${suite} COMMAND ${suite} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    set_tests_properties(${suite} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home-${suite};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-${suite}"
        TIMEOUT 120)
endforeach()

# The table of contents: entry positions in the layout and the PDF
# bookmarks. Reads the bookmarks back with QtPdf when it's installed (it
# comes with qt6-webengine); otherwise checks the file's text only.
find_package(Qt6 OPTIONAL_COMPONENTS Pdf)
add_executable(ContentsTests ContentsTests.cpp RenderTestHelpers.h)
target_link_libraries(ContentsTests PRIVATE pf2scribe_core Qt6::Test)
if(Qt6Pdf_FOUND)
    target_link_libraries(ContentsTests PRIVATE Qt6::Pdf)
    target_compile_definitions(ContentsTests PRIVATE SCRIBE_TEST_HAVE_QTPDF)
endif()
add_test(NAME ContentsTests COMMAND ContentsTests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(ContentsTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home-ContentsTests;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-ContentsTests"
    TIMEOUT 120)
