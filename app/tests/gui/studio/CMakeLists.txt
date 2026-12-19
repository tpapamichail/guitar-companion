include(${CMAKE_CURRENT_SOURCE_DIR}/../../support/ExactFloatCompare.cmake)

target_sources(gc_tests PRIVATE HostStudioAudioTests.cpp StudioFormatTests.cpp GuitarPanelTests.cpp StudioSnapshotTests.cpp TakesViewTests.cpp StudioRuntimeTests.cpp)
gc_tests_exact_float_compare(HostStudioAudioTests.cpp GuitarPanelTests.cpp StudioSnapshotTests.cpp TakesViewTests.cpp StudioRuntimeTests.cpp)
