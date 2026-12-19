target_sources(gc_tests PRIVATE MainComponentTests.cpp)
target_sources(gc_tests PRIVATE ThemeTests.cpp)
target_sources(gc_tests PRIVATE CommandRegistryTests.cpp)
target_sources(gc_tests PRIVATE AppShellTests.cpp SnapshotTests.cpp)

# Practice view, mixer and transport bar (WP15).
add_subdirectory(practice)
add_subdirectory(mixer)
