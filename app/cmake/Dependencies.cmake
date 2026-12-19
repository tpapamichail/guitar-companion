# Every third-party pin of the JUCE port (docs/JUCE_PORT_PLAN.md §1.3).
#
# Archives are downloaded once into GC_DOWNLOAD_CACHE (shared by every preset and
# cached in CI), verified against the hash below, and extracted by FetchContent
# into the build tree. The commit SHA of each tag is recorded next to it; GitHub
# archives are fetched by commit, so a moved tag cannot change what is built.
#
# Frozen after WP0. Changing a pin means updating URL, hash and commit together.

include(FetchContent)

get_filename_component(_gc_repo_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(GC_DOWNLOAD_CACHE "${_gc_repo_root}/build/juce/_downloads" CACHE PATH
    "Directory holding verified dependency archives (shared by all build trees)")

# gc_cached_archive(<out-var> <file-name> <url> <ALGO=hash>)
# Downloads <url> into the cache unless a file with the right hash is present.
function(gc_cached_archive out_var file_name url hash)
    string(REPLACE "=" ";" _hash_parts "${hash}")
    list(GET _hash_parts 0 _algo)
    list(GET _hash_parts 1 _expected)
    set(_local "${GC_DOWNLOAD_CACHE}/${file_name}")
    if(EXISTS "${_local}")
        file(${_algo} "${_local}" _actual)
        if(NOT _actual STREQUAL _expected)
            message(STATUS "Cached ${file_name} has the wrong hash; downloading again")
            file(REMOVE "${_local}")
        endif()
    endif()
    if(NOT EXISTS "${_local}")
        if(FETCHCONTENT_FULLY_DISCONNECTED)
            message(FATAL_ERROR "${file_name} is not in ${GC_DOWNLOAD_CACHE} and downloads are disabled")
        endif()
        message(STATUS "Downloading ${file_name}")
        file(DOWNLOAD "${url}" "${_local}.part"
            EXPECTED_HASH "${hash}" TLS_VERIFY ON STATUS _status)
        list(GET _status 0 _code)
        if(NOT _code EQUAL 0)
            file(REMOVE "${_local}.part")
            message(FATAL_ERROR "Download of ${url} failed: ${_status}")
        endif()
        file(RENAME "${_local}.part" "${_local}")
    endif()
    set(${out_var} "${_local}" PARENT_SCOPE)
endfunction()

# gc_declare(<name> <file-name> <url> <ALGO=hash> [extra FetchContent_Declare args])
# Every dependency except JUCE is SYSTEM so its headers do not trip our warnings.
macro(gc_declare name file_name url hash)
    if("${name}" STREQUAL "juce")
        set(_gc_system "")
    else()
        set(_gc_system SYSTEM)
    endif()
    gc_cached_archive(_gc_archive "${file_name}" "${url}" "${hash}")
    FetchContent_Declare(${name}
        URL "${_gc_archive}"
        URL_HASH "${hash}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        ${_gc_system}
        ${ARGN})
endmacro()

# --- JUCE 8.0.18-security (commit e929d107f59a7d14d826236bbe66fcc4ee46fdc8), AGPLv3 ---
gc_declare(juce juce-8.0.18-security.tar.gz
    https://github.com/juce-framework/JUCE/archive/e929d107f59a7d14d826236bbe66fcc4ee46fdc8.tar.gz
    SHA256=80de37d536220c7aefa9fc511d4a506dcf2bafc621ee7c0d7410ddd3ac7998db)

# --- Catch2 v3.16.1 (commit 08092139210881f01a34e60c5f2fd6afa0ea4024), BSL-1.0 ---
gc_declare(catch2 catch2-3.16.1.tar.gz
    https://github.com/catchorg/Catch2/archive/08092139210881f01a34e60c5f2fd6afa0ea4024.tar.gz
    SHA256=c66daf9f31712f673ebdffb074c90b5d7e61ea50adc6a1d2db95e798af027940)

# --- pffft (marton78) v1.3.2 (commit 74d3570c5f291814454447888ae6bcc4d986b4e3), BSD-like ---
gc_declare(pffft pffft-1.3.2.tar.gz
    https://github.com/marton78/pffft/archive/74d3570c5f291814454447888ae6bcc4d986b4e3.tar.gz
    SHA256=93cfdacb4c32e92044ef5361d30a120b8276b4c8091375aefee324a77ed2d068)

# --- signalsmith-linear 0.6.4 (commit de55e6a50ffcf6f8f43f649692d94691c7025151), MIT ---
# Declared here (first declaration wins) so Stretch's own git fetch is never used.
gc_declare(signalsmith-linear signalsmith-linear-0.6.4.tar.gz
    https://github.com/Signalsmith-Audio/linear/archive/de55e6a50ffcf6f8f43f649692d94691c7025151.tar.gz
    SHA256=cc39693d5c8bc96451b5503819bb82b2d88c1df450183c55595e5d9d4b517012)

# --- Signalsmith Stretch 1.4.0 (commit a670068d9aeb64913331d5cc29337b19a457a7df), MIT ---
gc_declare(signalsmith-stretch signalsmith-stretch-1.4.0.tar.gz
    https://github.com/Signalsmith-Audio/signalsmith-stretch/archive/a670068d9aeb64913331d5cc29337b19a457a7df.tar.gz
    SHA256=948b8382bb13f316d13536cdfe06111789a538e8fee7f7a531ee2aec94de1747)

# --- SQLite 3.55.0 amalgamation, public domain (SHA3-256 as published on sqlite.org) ---
gc_declare(sqlite sqlite-amalgamation-3550000.zip
    https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
    SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214)

# --- nlohmann/json v3.12.0 (commit 55f93686c01528224f448c19128836e7df245f72), MIT ---
gc_declare(nlohmann_json nlohmann-json-3.12.0.tar.gz
    https://github.com/nlohmann/json/archive/55f93686c01528224f448c19128836e7df245f72.tar.gz
    SHA256=67f4cdd9ca930c9c1e130af4a437c7fc98fab77a2846fc2d2a14b4943831f8ef)

# --- reproc / reproc++ v14.2.7 (commit 06034a7fca1ec46eddb4997f7764db89380c5216), MIT ---
gc_declare(reproc reproc-14.2.7.tar.gz
    https://github.com/DaanDeMeyer/reproc/archive/06034a7fca1ec46eddb4997f7764db89380c5216.tar.gz
    SHA256=8644fd3746efb1d88d6b476469002a8533d9a7bb2c377e4ed31d6ca3ad7a216b
    # Windows: keep empty arguments (see PatchReproc.cmake).
    PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchReproc.cmake")

# --- utfcpp v4.2.0 (commit 2d8e20b22dcb3e9b3c4f52103182ebda949c6089), BSL-1.0 ---
# TagLib's git submodule at its v2.3.2 commit; archives do not include submodules.
gc_declare(utfcpp utfcpp-4.2.0.tar.gz
    https://github.com/nemtrif/utfcpp/archive/2d8e20b22dcb3e9b3c4f52103182ebda949c6089.tar.gz
    SHA256=406eaa9369a9050027763a7a0e0683d8e5fa28105738ae4622f2e7387c2a2684
    SOURCE_SUBDIR _gc_headers_only)

# --- TagLib v2.3.2 (commit deadc2990767dfbda0701e0ab35fdeea653db08f), LGPL-2.1 / MPL-1.1 ---
gc_declare(taglib taglib-2.3.2.tar.gz
    https://github.com/taglib/taglib/archive/deadc2990767dfbda0701e0ab35fdeea653db08f.tar.gz
    SHA256=98956c96c1c52df4747f619a4c4a3760d162e53dd0335dd09e6d59bf82a5dfba)

# --- utf8proc v2.12.0 (commit 79cdd5ab40c79afa559f689ffc13b76812dee1ac), MIT ---
gc_declare(utf8proc utf8proc-2.12.0.tar.gz
    https://github.com/JuliaStrings/utf8proc/archive/79cdd5ab40c79afa559f689ffc13b76812dee1ac.tar.gz
    SHA256=e8fadfcd531d65525cbef157b866c5408e2e3f0d7c0f3aefb0bce01a7a08e35d)

# ---------------------------------------------------------------------------------
# Options for the dependencies' own CMake projects (set before they are added).
set(BUILD_SHARED_LIBS OFF)

set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(JUCE_COPY_PLUGIN_AFTER_BUILD OFF CACHE BOOL "" FORCE)

set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)

set(PFFFT_USE_TYPE_DOUBLE OFF CACHE BOOL "" FORCE)
set(PFFFT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PFFFT_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(PFFFT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PFFFT_USE_FFTPACK OFF CACHE BOOL "" FORCE)
set(INSTALL_PFFFT OFF CACHE BOOL "" FORCE)
set(CMAKE_DISABLE_FIND_PACKAGE_MIPP ON)   # pffft benchmark-only helpers
set(CMAKE_DISABLE_FIND_PACKAGE_PAPI ON)

# One FFT on every OS: Stretch runs on pffft, never Accelerate (plan §1.3).
set(SIGNALSMITH_USE_PFFFT ON CACHE BOOL "" FORCE)
set(SIGNALSMITH_USE_ACCELERATE OFF CACHE BOOL "" FORCE)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)

set(REPROC++ ON CACHE BOOL "" FORCE)
set(REPROC_TEST OFF CACHE BOOL "" FORCE)
set(REPROC_EXAMPLES OFF CACHE BOOL "" FORCE)
set(REPROC_INSTALL OFF CACHE BOOL "" FORCE)
set(REPROC_MULTITHREADED ON CACHE BOOL "" FORCE)

set(UTF8PROC_INSTALL OFF CACHE BOOL "" FORCE)
set(UTF8PROC_ENABLE_TESTING OFF CACHE BOOL "" FORCE)

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
set(WITH_ZLIB OFF CACHE BOOL "" FORCE)
set(ENABLE_CCACHE OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(juce catch2 pffft signalsmith-linear signalsmith-stretch
    nlohmann_json reproc utf8proc utfcpp)

# TagLib finds utfcpp through this include directory (its submodule is not in the archive).
set(utf8cpp_INCLUDE_DIR "${utfcpp_SOURCE_DIR}/source" CACHE PATH "" FORCE)
FetchContent_MakeAvailable(taglib)

# SQLite amalgamation, compiled like the system library (serialized threading).
FetchContent_MakeAvailable(sqlite)
add_library(gc_sqlite STATIC "${sqlite_SOURCE_DIR}/sqlite3.c")
target_include_directories(gc_sqlite SYSTEM PUBLIC "${sqlite_SOURCE_DIR}")
target_compile_definitions(gc_sqlite PRIVATE SQLITE_THREADSAFE=1)
set_target_properties(gc_sqlite PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(gc_sqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# TagLib's in-tree target has no build-time include directories; consumers use
# the installed layout (<taglib/xyz.h>), which this interface target recreates.
add_library(gc_taglib INTERFACE)
set(_gc_taglib_dirs taglib taglib/toolkit taglib/mpeg taglib/mpeg/id3v1 taglib/mpeg/id3v2
    taglib/mpeg/id3v2/frames taglib/mp4 taglib/flac taglib/riff taglib/riff/wav
    taglib/riff/aiff taglib/ogg taglib/ogg/xiph taglib/ape)
set(_gc_taglib_include "${CMAKE_BINARY_DIR}/gc_taglib_include")
file(MAKE_DIRECTORY "${_gc_taglib_include}/taglib")
foreach(_dir IN LISTS _gc_taglib_dirs)
    # Templates (tlist.tcc, tmap.tcc) are included by the headers, as in the install.
    file(GLOB _headers "${taglib_SOURCE_DIR}/${_dir}/*.h" "${taglib_SOURCE_DIR}/${_dir}/*.tcc")
    foreach(_header IN LISTS _headers)
        get_filename_component(_name "${_header}" NAME)
        configure_file("${_header}" "${_gc_taglib_include}/taglib/${_name}" COPYONLY)
    endforeach()
endforeach()
target_include_directories(gc_taglib SYSTEM INTERFACE "${_gc_taglib_include}"
    "${_gc_taglib_include}/taglib")
target_link_libraries(gc_taglib INTERFACE tag)
