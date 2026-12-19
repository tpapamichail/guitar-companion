include(${CMAKE_CURRENT_SOURCE_DIR}/../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE AudioFileIOTests.cpp StretcherTests.cpp)
gc_tests_exact_float_compare(AudioFileIOTests.cpp StretcherTests.cpp)
target_sources(gc_tests PRIVATE BackingStabilizerTests.cpp VocalLevelerTests.cpp WaveformTests.cpp)
gc_tests_exact_float_compare(BackingStabilizerTests.cpp VocalLevelerTests.cpp WaveformTests.cpp)
target_sources(gc_tests PRIVATE MultitrackPlayerTests.cpp PracticeTransportTests.cpp RealtimeClockTests.cpp)
gc_tests_exact_float_compare(MultitrackPlayerTests.cpp PracticeTransportTests.cpp RealtimeClockTests.cpp)
