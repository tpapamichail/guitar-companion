target_sources(gc_tests PRIVATE JsonNumbersTests.cpp SongCodecTests.cpp)
gc_tests_exact_float_compare(JsonNumbersTests.cpp SongCodecTests.cpp)

# WP12
target_sources(gc_tests PRIVATE SettingsStoreTests.cpp AppLanguageTests.cpp AppearanceSettingsTests.cpp)
gc_tests_exact_float_compare(SettingsStoreTests.cpp)
target_compile_definitions(gc_tests PRIVATE GC_RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../resources")
