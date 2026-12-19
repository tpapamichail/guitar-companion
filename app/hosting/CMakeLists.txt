# gc_hosting: audio device and plug-in hosting on top of gc_core (no own UI).
add_library(gc_hosting STATIC)
gc_target_defaults(gc_hosting)
target_include_directories(gc_hosting PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(gc_hosting PUBLIC gc_core)
target_sources(gc_hosting PRIVATE
    src/PluginFormats.cpp
    src/AudioHost.cpp
    src/DeviceList.cpp
    src/PluginCatalog.cpp
    src/PluginScanProcess.cpp
    src/PluginSlot.cpp)
