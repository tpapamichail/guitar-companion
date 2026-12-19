target_sources(gc_core PRIVATE
    AppController.cpp
    AppControllerAnalysis.cpp
    AppControllerMix.cpp
    AppControllerImport.cpp
    AppControllerExecutor.cpp)

# WP17: the guitar studio.
target_sources(gc_core PRIVATE StudioController.cpp)

# Install GPU support (plan §0.1).
target_sources(gc_core PRIVATE GpuSupport.cpp)
