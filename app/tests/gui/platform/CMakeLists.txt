# WP18: platform integration.
target_sources(gc_tests PRIVATE
    SwiftPreferencesTests.cpp
    MicrophonePermissionTests.cpp
    WindowStateKeeperTests.cpp
    LegacyPluginTests.cpp
    WindowChromeTests.cpp
    WorkerSidecarTests.cpp)

# The development worker sidecar written next to the app executable.
add_dependencies(gc_tests GuitarCompanion)
target_compile_definitions(gc_tests PRIVATE
    GC_DEV_WORKER_PYTHON_VALUE="$<$<CONFIG:Debug>:${GC_DEV_WORKER_PYTHON}>"
    GC_APP_EXECUTABLE_DIR="$<TARGET_FILE_DIR:GuitarCompanion>")

# The built bundle's Info.plist and InfoPlist.strings (macOS).
if(APPLE)
    target_sources(gc_tests PRIVATE InfoPlistTests.cpp)
    add_dependencies(gc_tests GuitarCompanion)
    target_compile_definitions(gc_tests PRIVATE GC_APP_BUNDLE="$<TARGET_BUNDLE_DIR:GuitarCompanion>")
endif()
