target_sources(gc_tests PRIVATE MainComponentTests.cpp)
target_sources(gc_tests PRIVATE ThemeTests.cpp)
target_sources(gc_tests PRIVATE CommandRegistryTests.cpp)
target_sources(gc_tests PRIVATE AppShellTests.cpp SnapshotTests.cpp)

# WP17: the guitar studio and settings.
add_subdirectory(studio)
add_subdirectory(settings)
