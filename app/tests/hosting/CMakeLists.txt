include(${CMAKE_CURRENT_SOURCE_DIR}/../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE PluginFormatsTests.cpp)

# WP9: audio device and plug-in hosting.
target_sources(gc_tests PRIVATE
    AudioThreadHandoffTests.cpp
    AudioDevicesTests.cpp
    AudioHostTests.cpp
    PluginSlotTests.cpp
    PluginCatalogTests.cpp
    GuitarRigPluginTests.cpp)
gc_tests_exact_float_compare(AudioHostTests.cpp PluginSlotTests.cpp)

# Stands in for the app binary as the out-of-process plug-in scanner.
add_executable(gc_plugin_scan_helper PluginScanHelper.cpp)
gc_target_defaults(gc_plugin_scan_helper)
target_link_libraries(gc_plugin_scan_helper PRIVATE gc_hosting)
add_dependencies(gc_tests gc_plugin_scan_helper)
target_compile_definitions(gc_tests PRIVATE
    GC_TEST_PLUGIN_SCANNER="$<TARGET_FILE:gc_plugin_scan_helper>")
