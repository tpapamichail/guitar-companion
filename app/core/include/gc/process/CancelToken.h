#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace gc::process
{
/** A shareable cancellation flag (the C++ stand-in for Swift task
    cancellation). Copies share one state. Handlers run once, on the thread
    that cancels, or immediately when added to an already cancelled token. */
class CancelToken
{
public:
    CancelToken() : state (std::make_shared<State>()) {}

    void cancel() const
    {
        std::vector<std::function<void()>> handlers;
        {
            const std::scoped_lock lock (state->mutex);
            if (state->cancelled)
                return;
            state->cancelled = true;
            handlers.swap (state->handlers);
        }
        for (auto& handler : handlers)
            handler();
    }

    bool isCancelled() const
    {
        const std::scoped_lock lock (state->mutex);
        return state->cancelled;
    }

    /** Runs `handler` on cancellation (now, if already cancelled). */
    void onCancel (std::function<void()> handler) const
    {
        {
            const std::scoped_lock lock (state->mutex);
            if (! state->cancelled)
            {
                state->handlers.push_back (std::move (handler));
                return;
            }
        }
        handler();
    }

private:
    struct State
    {
        std::mutex mutex;
        bool cancelled = false;
        std::vector<std::function<void()>> handlers;
    };
    std::shared_ptr<State> state;
};
} // namespace gc::process
