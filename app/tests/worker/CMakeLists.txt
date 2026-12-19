target_sources(gc_tests PRIVATE
    WorkerProtocolTests.cpp
    ModelSelectionTests.cpp
    WorkerLocatorTests.cpp
    WorkerClientTests.cpp
    WorkerIntegrationTests.cpp
    SeparationServiceTests.cpp)

# The ported Swift tests compare floats exactly, on purpose.
gc_tests_exact_float_compare(WorkerProtocolTests.cpp WorkerClientTests.cpp SeparationServiceTests.cpp)
