target_sources(gc_tests PRIVATE
    AppControllerTests.cpp
    AppControllerAnalysisTests.cpp
    AppControllerMixTests.cpp
    AppControllerImportTests.cpp
    AppControllerCommandsTests.cpp
    AppControllerExecutorTests.cpp)

# The ported flows compare stored floats exactly, on purpose.
gc_tests_exact_float_compare(AppControllerTests.cpp AppControllerAnalysisTests.cpp AppControllerMixTests.cpp)

# WP17: the guitar studio.
target_sources(gc_tests PRIVATE StudioControllerTests.cpp)
gc_tests_exact_float_compare(StudioControllerTests.cpp)
