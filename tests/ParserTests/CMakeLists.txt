# The Scribe markdown parser on its own (shared renderer code: this suite
# is written to be copied to pf2monster unchanged).
add_executable(ScribeParserTests ScribeParserTests.cpp)
target_link_libraries(ScribeParserTests PRIVATE pf2scribe_core Qt6::Test)
add_test(NAME ScribeParserTests COMMAND ScribeParserTests)
set_tests_properties(ScribeParserTests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 60)
