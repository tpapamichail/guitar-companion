#include "gc/studio/InputSession.h"

namespace gc::studio
{
InputSession::Request InputSession::beginOpen (Purpose requested)
{
    if (current != nullptr)
        return { current, std::nullopt };
    if (purpose.has_value())
        return {};
    purpose = requested;
    return { nullptr, generation };
}

std::shared_ptr<SessionInput> InputSession::completeOpen (std::uint64_t token, std::shared_ptr<SessionInput> prepared)
{
    if (token != generation || current != nullptr)
        return nullptr;
    if (prepared == nullptr)
    {
        purpose.reset();
        return nullptr;
    }
    try
    {
        prepared->start();
    }
    catch (...)
    {
        purpose.reset();
        throw;
    }
    current = std::move (prepared);
    return current;
}

void InputSession::failOpen (std::uint64_t token)
{
    if (token == generation && current == nullptr)
        purpose.reset();
}

std::shared_ptr<SessionInput> InputSession::open (Purpose requested,
                                                  const std::function<std::shared_ptr<SessionInput>()>& prepare)
{
    const auto request = beginOpen (requested);
    if (! request.token.has_value())
        return request.existing;
    std::shared_ptr<SessionInput> prepared;
    try
    {
        prepared = prepare();
    }
    catch (...)
    {
        failOpen (*request.token);
        throw;
    }
    return completeOpen (*request.token, std::move (prepared));
}

bool InputSession::isManual() const
{
    return purpose == Purpose::manual;
}

bool InputSession::isOpeningForTake() const
{
    return purpose == Purpose::take && current == nullptr;
}

void InputSession::endTake()
{
    if (purpose == Purpose::take)
        close();
    else if (current != nullptr)
        current->detachCapture();
}

void InputSession::close()
{
    ++generation;
    if (current != nullptr)
    {
        current->detachCapture();
        current->detachTuner();
        current->stop();
    }
    current.reset();
    purpose.reset();
}
} // namespace gc::studio
