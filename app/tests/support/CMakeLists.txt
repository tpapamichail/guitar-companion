include(${CMAKE_CURRENT_SOURCE_DIR}/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE LibraryVersionsTests.cpp UuidTests.cpp DateTests.cpp)
gc_tests_exact_float_compare(DateTests.cpp)

# WP12
target_sources(gc_tests PRIVATE LocalizationTests.cpp)
