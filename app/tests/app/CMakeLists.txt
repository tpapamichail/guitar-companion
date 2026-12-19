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

# Install GPU support (plan §0.1).
target_sources(gc_tests PRIVATE GpuSupportTests.cpp)

# WP20: the packaged app's headless worker check.
target_sources(gc_tests PRIVATE WorkerCheckTests.cpp)
