# gc_target_defaults(<target>): flags for every first-party target.
# JUCE's recommended warning set; not -Werror (CI keeps warnings visible instead).
function(gc_target_defaults target)
    target_link_libraries(${target} PRIVATE
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    if(MSVC)
        target_compile_options(${target} PRIVATE /bigobj /utf-8 /permissive-)
    endif()
endfunction()
