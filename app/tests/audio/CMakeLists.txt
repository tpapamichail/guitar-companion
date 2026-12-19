include(${CMAKE_CURRENT_SOURCE_DIR}/../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE AudioFileIOTests.cpp)
gc_tests_exact_float_compare(AudioFileIOTests.cpp)
