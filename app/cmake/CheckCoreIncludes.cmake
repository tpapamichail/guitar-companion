# CTest "CheckCoreIncludes": gc_core must not depend on GUI or plug-in hosting
# JUCE modules (plan §1.2). Fails when a file under core/ includes one of them.
add_test(NAME CheckCoreIncludes
    COMMAND "${CMAKE_COMMAND}"
        "-DCORE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/core"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckCoreIncludesScript.cmake")

# The script's own regression test: a fixture tree with a forbidden include must fail.
add_test(NAME CheckCoreIncludesRejectsGuiInclude
    COMMAND "${CMAKE_COMMAND}"
        "-DCORE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/check-core-includes/bad-core"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckCoreIncludesScript.cmake")
set_tests_properties(CheckCoreIncludesRejectsGuiInclude PROPERTIES
    PASS_REGULAR_EXPRESSION "Forbidden include in [^\n]*Bad\\.cpp: juce_gui_basics")
