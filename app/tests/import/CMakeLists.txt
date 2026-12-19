include(${CMAKE_CURRENT_SOURCE_DIR}/../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE AudioSnifferTests.cpp ArtworkTests.cpp MetadataReaderTests.cpp
    AudioDecodersTests.cpp AudioImporterTests.cpp LyricsSearchTests.cpp
    URLDownloaderTests.cpp)
gc_tests_exact_float_compare(AudioDecodersTests.cpp AudioImporterTests.cpp LyricsSearchTests.cpp)
