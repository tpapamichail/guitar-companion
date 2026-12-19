# WP18: platform integration — Swift settings import, microphone permission,
# window state persistence.
target_sources(gc_ui PRIVATE
    SwiftPreferences.cpp
    MicrophonePermission.cpp
    WindowStateKeeper.cpp
    LegacyPlugin.cpp
    NativeText.cpp
    WindowChrome.cpp)
if(APPLE)
    target_sources(gc_ui PRIVATE MicrophonePermission_mac.mm NativeText_mac.mm WindowChrome_mac.mm)
    target_link_libraries(gc_ui PRIVATE "-framework AVFoundation")
endif()

# The localised Info.plist strings (microphone usage text) in the app bundle.
if(APPLE)
    foreach(_gc_lang IN ITEMS en el)
        set(_gc_strings "${PROJECT_SOURCE_DIR}/packaging/macos/${_gc_lang}.lproj/InfoPlist.strings")
        target_sources(GuitarCompanion PRIVATE "${_gc_strings}")
        set_source_files_properties("${_gc_strings}" TARGET_DIRECTORY GuitarCompanion
            PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/${_gc_lang}.lproj")
    endforeach()
endif()
