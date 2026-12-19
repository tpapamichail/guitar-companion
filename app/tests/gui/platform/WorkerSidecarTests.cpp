// Development builds configured with -DGC_DEV_WORKER_PYTHON=<python> write
// worker-python.txt next to the app executable (macOS: Contents/MacOS), where
// WorkerLocator looks for it.
#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

TEST_CASE ("A debug build writes the development worker Python next to the executable", "[platform][worker-sidecar]")
{
    const juce::String configured { GC_DEV_WORKER_PYTHON_VALUE };
    if (configured.isEmpty())
        SKIP ("GC_DEV_WORKER_PYTHON is not configured");

    const auto sidecar = juce::File (GC_APP_EXECUTABLE_DIR).getChildFile ("worker-python.txt");
    REQUIRE (sidecar.existsAsFile());
    CHECK (sidecar.loadFileAsString().trim() == configured);
#if JUCE_MAC
    CHECK (sidecar.getParentDirectory().getFileName() == "MacOS");
#endif
}
