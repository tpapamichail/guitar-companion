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

# WP20: the packaged app's headless worker check.
target_sources(gc_core PRIVATE WorkerCheck.cpp)
