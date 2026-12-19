# gc_test_plugin: a one-parameter VST3 gain plug-in, built only for the hosting tests.
# It compiles its own copy of the JUCE modules it needs (plug-in client code
# cannot share gc_juce).
juce_add_plugin(gc_test_plugin
    PRODUCT_NAME "GC Test Gain"
    COMPANY_NAME "Guitar Companion"
    BUNDLE_ID "app.guitarcompanion.testgain"
    PLUGIN_MANUFACTURER_CODE Gcmp
    PLUGIN_CODE Gcgn
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST TRUE)
target_sources(gc_test_plugin PRIVATE GainPlugin.cpp)
target_compile_definitions(gc_test_plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0)
target_link_libraries(gc_test_plugin
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
