# gc_core: domain logic, persistence, audio and analysis. No GUI, no plug-in
# hosting (enforced by the CheckCoreIncludes test).
#
# Each area adds its own sources in core/src/<area>/CMakeLists.txt with
#   target_sources(gc_core PRIVATE <files>)
# (no globbing). Creating that file is all a new area needs.
add_library(gc_core STATIC)
gc_target_defaults(gc_core)

target_include_directories(gc_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_link_libraries(gc_core
    PUBLIC
        gc_juce
        nlohmann_json::nlohmann_json
        signalsmith-stretch
        PFFFT
    PRIVATE
        gc_sqlite
        gc_taglib
        reproc++
        utf8proc)

set(GC_CORE_AREAS support domain persist library import process worker audio analysis
    export studio app)
foreach(_area IN LISTS GC_CORE_AREAS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/${_area}/CMakeLists.txt")
        add_subdirectory(src/${_area})
    endif()
endforeach()
