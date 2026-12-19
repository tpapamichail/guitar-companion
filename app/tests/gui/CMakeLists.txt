target_sources(gc_tests PRIVATE MainComponentTests.cpp)
target_sources(gc_tests PRIVATE ThemeTests.cpp TypographyTests.cpp LookAndFeelTests.cpp)
target_sources(gc_tests PRIVATE CommandRegistryTests.cpp)
target_sources(gc_tests PRIVATE AppShellTests.cpp SnapshotTests.cpp)
# WP16
add_subdirectory(chordguide)
add_subdirectory(lyrics)
add_subdirectory(statistics)


# Practice view, mixer and transport bar (WP15).
add_subdirectory(practice)
add_subdirectory(mixer)

# WP17: the guitar studio and settings.
add_subdirectory(studio)
add_subdirectory(settings)
target_sources(gc_tests PRIVATE AppWiringTests.cpp)
add_subdirectory(library)
add_subdirectory(detail)

# WP18: platform integration.
add_subdirectory(platform)
# WP19: debug automation (shortcut self-test).
target_sources(gc_tests PRIVATE DebugAutomationTests.cpp)
# Final parity: accessibility.
add_subdirectory(accessibility)
