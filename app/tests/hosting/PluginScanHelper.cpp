// gc_plugin_scan_helper: stands in for the app binary in the hosting tests.
// It handles `--gc-scan-plugin` exactly like the app (PluginScanProcess::runChild);
// identifiers containing "crash-me" or "hang-me" simulate a plug-in that crashes
// or hangs while it is being scanned.
#include "gc/hosting/PluginScanProcess.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <cstdlib>
#include <thread>

#if defined(_WIN32)
    #include <stdlib.h>
#endif

int main (int argc, char* argv[])
{
    juce::StringArray arguments;
    for (int i = 1; i < argc; ++i)
        arguments.add (juce::String::fromUTF8 (argv[i]));

    if (arguments.size() >= 3 && arguments[2].contains ("crash-me"))
    {
#if defined(_WIN32)
        // No "abort() has been called" dialog or error report: just die like a crash.
        _set_abort_behavior (0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
        std::abort();
    }
    if (arguments.size() >= 3 && arguments[2].contains ("hang-me"))
        for (;;)
            std::this_thread::sleep_for (std::chrono::seconds (1));

    juce::ScopedJuceInitialiser_GUI juce;
    return gc::hosting::PluginScanProcess::runChild (arguments).value_or (2);
}
