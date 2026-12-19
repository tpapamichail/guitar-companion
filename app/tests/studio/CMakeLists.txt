target_sources(gc_tests PRIVATE RigSettingsTests.cpp TunerTests.cpp TakeAlignmentTests.cpp)
gc_tests_exact_float_compare(RigSettingsTests.cpp TunerTests.cpp)
