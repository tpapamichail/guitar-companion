include(${CMAKE_CURRENT_SOURCE_DIR}/../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE ExportOptionsTests.cpp ExportSelectionTests.cpp MixdownExporterTests.cpp)
gc_tests_exact_float_compare(ExportOptionsTests.cpp ExportSelectionTests.cpp MixdownExporterTests.cpp)
