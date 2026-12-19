#include "gc/app/WorkerCheck.h"

namespace gc::app
{
namespace
{
const juce::String flag ("--gc-worker-check");
}

std::optional<WorkerCheck::Request> WorkerCheck::requested (const juce::StringArray& arguments, const juce::File& workingDirectory)
{
    for (int i = 0; i < arguments.size(); ++i)
    {
        const auto& argument = arguments[i];
        juce::String value;
        if (argument == flag)
        {
            if (i + 1 < arguments.size() && ! arguments[i + 1].startsWith ("-"))
                value = arguments[i + 1];
        }
        else if (argument.startsWith (flag + "="))
            value = argument.fromFirstOccurrenceOf ("=", false, false);
        else
            continue;

        Request request;
        if (value.isNotEmpty())
            request.report = workingDirectory.getChildFile (value.unquoted());
        return request;
    }
    return std::nullopt;
}

std::optional<WorkerCheck::Result> WorkerCheck::evaluate (const WorkerStatus& status, double elapsedSeconds, double timeoutSeconds)
{
    switch (status.state)
    {
        case WorkerStatus::State::connecting:
            if (elapsedSeconds < timeoutSeconds)
                return std::nullopt;
            return Result { 1, "FAIL the worker did not answer within " + std::to_string (static_cast<int> (timeoutSeconds)) + " s" };
        case WorkerStatus::State::unavailable:
            return Result { 1, "FAIL " + status.message };
        case WorkerStatus::State::ready:
            break;
    }
    const auto& info = status.info;
    if (info.startupError)
        return Result { 1, "FAIL " + *info.startupError };
    std::string devices;
    for (const auto& device : info.devices)
        devices += (devices.empty() ? "" : ",") + device;
    return Result { 0, "ready protocol=" + std::to_string (info.protocolVersion) + " backend=" + info.backend.value_or ("unknown")
                           + " device=" + info.device + " devices=" + devices };
}
} // namespace gc::app
