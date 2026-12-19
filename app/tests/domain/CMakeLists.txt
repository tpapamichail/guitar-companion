target_sources(gc_tests PRIVATE
    StemKindTests.cpp
    MixerStateTests.cpp
    SavedMixTests.cpp
    PracticeDataTests.cpp
    LoopRegionTests.cpp
    PracticePresetTests.cpp
    SongInfoTests.cpp
    PracticeSessionStateTests.cpp
    PracticeStatsTests.cpp
    TakeTests.cpp)

# The ported Swift tests compare floats exactly, on purpose.
gc_tests_exact_float_compare(
    StemKindTests.cpp MixerStateTests.cpp SavedMixTests.cpp PracticeDataTests.cpp LoopRegionTests.cpp
    PracticePresetTests.cpp SongInfoTests.cpp PracticeSessionStateTests.cpp PracticeStatsTests.cpp TakeTests.cpp)
