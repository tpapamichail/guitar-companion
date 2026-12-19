# gc_tests: one Catch2 binary for every first-party library.
#
# Each area adds its test files in tests/<area>/CMakeLists.txt with
#   target_sources(gc_tests PRIVATE <Name>Tests.cpp)
# (one file per ported Swift test file, same base name; no globbing).
add_executable(gc_tests JuceTestListener.cpp SmokeTests.cpp)
gc_target_defaults(gc_tests)
target_include_directories(gc_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gc_tests PRIVATE gc_ui gc_sqlite Catch2::Catch2WithMain)
target_compile_definitions(gc_tests PRIVATE
    GC_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

set(GC_TEST_AREAS support domain persist library import process worker audio analysis
    export studio app hosting gui)
foreach(_area IN LISTS GC_TEST_AREAS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_area}/CMakeLists.txt")
        add_subdirectory(${_area})
    endif()
endforeach()

# Tiny VST3 gain plug-in used to test hosting on every OS.
add_subdirectory(plugin)
add_dependencies(gc_tests gc_test_plugin_VST3)
# The .vst3 bundle path (may contain generator expressions, evaluated per config).
get_target_property(_gc_plugin_bundle gc_test_plugin_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
target_compile_definitions(gc_tests PRIVATE GC_TEST_PLUGIN_VST3="${_gc_plugin_bundle}")

add_test(NAME gc_tests
    COMMAND gc_tests --reporter console
        "--reporter" "JUnit::out=${CMAKE_BINARY_DIR}/gc_tests-junit.xml")
