# gc_juce: the only target that links JUCE module targets.
#
# JUCE modules compile their sources into each consumer, so every first-party
# library links this one static aggregate instead of the modules (avoids
# duplicate symbols). Its compile definitions and include directories are
# re-exported so consumers see the same module configuration.

add_library(gc_juce STATIC)

target_link_libraries(gc_juce
    PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_data_structures
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_dsp
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_audio_processors
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_gc_juce_curl 1)
    target_link_libraries(gc_juce PUBLIC juce::pkgconfig_JUCE_CURL_LINUX_DEPS)
else()
    set(_gc_juce_curl 0)
endif()

target_compile_definitions(gc_juce
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=${_gc_juce_curl}
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_FLAC=1
        JUCE_USE_WINDOWS_MEDIA_FORMAT=1
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=$<IF:$<PLATFORM_ID:Darwin>,1,0>
        JUCE_PLUGINHOST_LV2=$<IF:$<PLATFORM_ID:Linux>,1,0>
        JUCE_REPORT_APP_USAGE=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
    INTERFACE
        $<TARGET_PROPERTY:gc_juce,COMPILE_DEFINITIONS>)

target_include_directories(gc_juce
    INTERFACE $<TARGET_PROPERTY:gc_juce,INCLUDE_DIRECTORIES>)

set_target_properties(gc_juce PROPERTIES
    POSITION_INDEPENDENT_CODE TRUE
    VISIBILITY_INLINES_HIDDEN TRUE
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden)

if(MSVC)
    target_compile_options(gc_juce PRIVATE /bigobj /utf-8)
endif()
