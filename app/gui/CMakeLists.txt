# gc_ui: Components, LookAndFeel, commands and debug automation.
add_library(gc_ui STATIC)
gc_target_defaults(gc_ui)
target_include_directories(gc_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(gc_ui PUBLIC gc_hosting)
target_compile_definitions(gc_ui PUBLIC GC_DEBUG_AUTOMATION=$<BOOL:${GC_DEBUG_AUTOMATION}>)
target_sources(gc_ui PRIVATE
    src/GuitarCompanionApplication.cpp
    src/MainWindow.cpp
    src/SettingsWindow.cpp
    src/Theme.cpp
    src/Typography.cpp
    src/Icons.cpp
    src/Accessibility.cpp
    src/GcLookAndFeel.cpp
    src/CommandRegistry.cpp
    src/DisplayNames.cpp
    src/ArtworkComponent.cpp
    src/DebugFlags.cpp
    src/Snapshot.cpp
    src/AppControllerCommands.cpp
    src/AppWiring.cpp
    src/DebugWalkthrough.cpp)
# Library and song detail views (WP14).
add_subdirectory(src/library)
add_subdirectory(src/detail)
target_compile_definitions(gc_ui PRIVATE GC_APP_VERSION="${PROJECT_VERSION}")

# Translations (and later other resources) embedded in the app.
juce_add_binary_data(gc_resources
    HEADER_NAME GcBinaryData.h
    NAMESPACE gc_binary
    SOURCES "${PROJECT_SOURCE_DIR}/resources/i18n/el.txt")
set_target_properties(gc_resources PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
target_link_libraries(gc_ui PRIVATE gc_resources)

# The application: Main.cpp only; everything else lives in gc_ui.
# macOS Info.plist keys and their localisations: WP18 (packaging/macos, src/platform).
file(READ "${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in" _gc_info_plist)
if(_gc_info_plist MATCHES ";")
    message(FATAL_ERROR "packaging/macos/Info.plist.in must not contain ';' (CMake list separator)")
endif()
juce_add_gui_app(GuitarCompanion
    PLIST_TO_MERGE "${_gc_info_plist}"
    PRODUCT_NAME "Guitar Companion"
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Guitar Companion"
    BUNDLE_ID "app.guitarcompanion.GuitarCompanion"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icon/AppIcon-1024.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. Audio stays on this Mac.")
gc_target_defaults(GuitarCompanion)
target_sources(GuitarCompanion PRIVATE src/Main.cpp)
target_link_libraries(GuitarCompanion PRIVATE gc_ui)
target_compile_definitions(GuitarCompanion PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:GuitarCompanion,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:GuitarCompanion,JUCE_VERSION>")

# Development builds only: worker-python.txt next to the executable (macOS:
# Contents/MacOS), where WorkerLocator looks before the embedded runtime.
if(GC_DEV_WORKER_PYTHON AND NOT GC_EMBED_WORKER)
    file(GENERATE OUTPUT "$<TARGET_FILE_DIR:GuitarCompanion>/worker-python.txt"
         CONTENT "${GC_DEV_WORKER_PYTHON}\n"
         CONDITION $<CONFIG:Debug>)
endif()

# WP16: chord guide, lyrics, focus mode and statistics.
target_sources(gc_ui PRIVATE
    src/practice/FretDiagram.cpp
    src/practice/ChordGuide.cpp
    src/lyrics/LocalizedNumber.cpp
    src/lyrics/WordFlowLayout.cpp
    src/lyrics/LyricsReader.cpp
    src/lyrics/LyricsEditor.cpp
    src/lyrics/PracticeDisplay.cpp
    src/focus/FocusMode.cpp
    src/library/Statistics.cpp)

# Practice view, mixer and transport bar (WP15).
add_subdirectory(src/practice)
add_subdirectory(src/mixer)
# WP17: the guitar studio and the settings sections.
add_subdirectory(src/studio)
add_subdirectory(src/settings)

# WP18: platform integration (settings import, microphone, window state).
add_subdirectory(src/platform)
# WP19: the debug shortcut self-test (driven by --gc-debug-shortcut-test).
target_sources(gc_ui PRIVATE src/ShortcutSelfTest.cpp)
