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

# Trait badge rows and box styles: self-contained documents, checked for what
# holds whatever the fonts (positions relative to each other, colours).
foreach(suite TraitRowTests BoxStyleTests)
    add_executable(${suite} ${suite}.cpp RenderTestHelpers.h)
    target_link_libraries(${suite} PRIVATE pf2scribe_core Qt6::Test)
    add_test(NAME ${suite} COMMAND ${suite} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    set_tests_properties(${suite} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/home-${suite};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-${suite}"
        TIMEOUT 120)
endforeach()
