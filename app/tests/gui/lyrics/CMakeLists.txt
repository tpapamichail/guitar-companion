target_sources(gc_tests PRIVATE WordFlowLayoutTests.cpp LyricsReaderTests.cpp LyricsEditorTests.cpp PracticeDisplayTests.cpp
    PracticeSnapshotTests.cpp)
gc_tests_exact_float_compare(WordFlowLayoutTests.cpp LyricsReaderTests.cpp)
