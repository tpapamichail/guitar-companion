# WP18: platform integration — Swift settings import, microphone permission,
# window state persistence.
target_sources(gc_ui PRIVATE
    SwiftPreferences.cpp
    MicrophonePermission.cpp
    WindowStateKeeper.cpp)
if(APPLE)
    target_sources(gc_ui PRIVATE MicrophonePermission_mac.mm)
    target_link_libraries(gc_ui PRIVATE "-framework AVFoundation")
endif()
