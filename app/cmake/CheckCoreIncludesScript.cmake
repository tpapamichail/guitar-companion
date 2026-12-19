# Usage: cmake -DCORE_DIR=<dir> -P CheckCoreIncludesScript.cmake
# Fails if any header or source under CORE_DIR includes a JUCE GUI or plug-in
# hosting module. The single allowed exception (plan §1.2) is Artwork.cpp, which
# may use the juce_graphics image codecs.
if(NOT IS_DIRECTORY "${CORE_DIR}")
    message(FATAL_ERROR "CORE_DIR '${CORE_DIR}' is not a directory")
endif()

set(_forbidden "juce_gui_[a-z_]+|juce_graphics|juce_audio_processors[a-z_]*|juce_audio_utils|JuceHeader\\.h")
set(_allowed_graphics "src/import/Artwork.cpp")

file(GLOB_RECURSE _files RELATIVE "${CORE_DIR}"
    "${CORE_DIR}/*.h" "${CORE_DIR}/*.hpp" "${CORE_DIR}/*.cpp" "${CORE_DIR}/*.mm")
list(SORT _files)

set(_violations 0)
foreach(_file IN LISTS _files)
    file(STRINGS "${CORE_DIR}/${_file}" _lines REGEX "^[ \t]*#[ \t]*include")
    foreach(_line IN LISTS _lines)
        if(_line MATCHES "[<\"/](${_forbidden})")
            set(_module "${CMAKE_MATCH_1}")
            if(_module STREQUAL "juce_graphics" AND _file STREQUAL _allowed_graphics)
                continue()
            endif()
            message(STATUS "Forbidden include in ${_file}: ${_module}")
            math(EXPR _violations "${_violations} + 1")
        endif()
    endforeach()
endforeach()

list(LENGTH _files _count)
if(_violations GREATER 0)
    message(FATAL_ERROR "gc_core must not include GUI or hosting JUCE modules (${_violations} found)")
endif()
message(STATUS "CheckCoreIncludes: ${_count} files clean")
