target_sources(gc_tests PRIVATE
    WorkerProtocolTests.cpp
    ModelSelectionTests.cpp)

# The ported Swift tests compare floats exactly, on purpose.
gc_tests_exact_float_compare(WorkerProtocolTests.cpp)
