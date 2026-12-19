#include "gc/gui/AppWiring.h"

#include "gc/gui/DebugFlags.h"
#include "gc/hosting/PluginScanProcess.h"
#include "gc/worker/WorkerLocator.h"

namespace gc::gui
{
void AudioHostOutput::songLoaded (double sampleRate)
{
    error = audioHost.status().isOpen ? audioHost.setSampleRate (sampleRate) : juce::String();
    if (error.isNotEmpty())
        DBG ("Audio device: " << error);
}

bool allowsAnotherInstance (const juce::StringArray& arguments)
{
    if (arguments.contains (hosting::PluginScanProcess::flag))
        return true;
    return DebugFlags::parse (arguments).isActive();
}

app::AppControllerOptions::WorkerFactory makeWorkerFactory (const AppPaths& paths)
{
    return [paths, context = worker::WorkerLocator::currentContext()] (
               const worker::WorkerOptions& options) -> std::shared_ptr<worker::WorkerConnection> {
        auto launch = worker::WorkerLocator::launch (paths, context, options);
        if (! launch)
            return nullptr;
        return std::make_shared<worker::ClientConnection> (std::move (*launch));
    };
}
} // namespace gc::gui
