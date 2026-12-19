target_sources(gc_tests PRIVATE AppPathsTests.cpp LibraryManagerTests.cpp LibraryQueryTests.cpp LibraryStoreTests.cpp
    TextFoldTests.cpp)
gc_tests_exact_float_compare(LibraryStoreTests.cpp)
