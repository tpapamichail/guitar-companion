# Guitar Companion — JUCE 8 port. Licensed AGPL-3.0 (see app/LICENSE).
#
# Frozen after WP0: later work packages add sources through the per-area
# CMakeLists.txt files under core/src/<area>/ and tests/<area>/ (see README).
cmake_minimum_required(VERSION 3.25)

# Embedded debug info (/Z7) keeps MSVC builds cacheable by ccache.
if(NOT DEFINED CMAKE_MSVC_DEBUG_INFORMATION_FORMAT)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
endif()

project(GuitarCompanion VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(GC_BUILD_TESTS "Build gc_tests and gc_test_plugin" ON)
option(GC_EMBED_WORKER "Embed the Python worker runtime in the app package" OFF)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(_gc_debug_automation_default ON)
else()
    set(_gc_debug_automation_default OFF)
endif()
option(GC_DEBUG_AUTOMATION "Compile the debug automation (snapshots, scripted import)"
    ${_gc_debug_automation_default})
set(GC_DEV_WORKER_PYTHON "" CACHE FILEPATH
    "Development builds only: worker Python written to worker-python.txt next to the executable")

# Use ccache when available unless the caller chose a launcher.
find_program(GC_CCACHE_PROGRAM NAMES ccache)
if(GC_CCACHE_PROGRAM AND NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
    set(CMAKE_C_COMPILER_LAUNCHER "${GC_CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${GC_CCACHE_PROGRAM}")
    message(STATUS "Using ccache: ${GC_CCACHE_PROGRAM}")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CompilerWarnings)
include(Dependencies)
include(JuceAggregate)

add_subdirectory(core)
add_subdirectory(hosting)
add_subdirectory(gui)

if(GC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
    include(CheckCoreIncludes)
endif()
