set(_gc_analysis_tests MusicTheoryTests.cpp MeterTypeTests.cpp
    SongAnalysisTests.cpp ChordGuideTests.cpp ExtendedChordTests.cpp MeterModelTests.cpp MetronomeModelTests.cpp
    AnalysisTests.cpp AdaptiveBeatTests.cpp ChordAccuracyTests.cpp MeterEstimatorTests.cpp
    LyricsTests.cpp TranscriptionTests.cpp)
target_sources(gc_tests PRIVATE ${_gc_analysis_tests})
gc_tests_exact_float_compare(${_gc_analysis_tests})
