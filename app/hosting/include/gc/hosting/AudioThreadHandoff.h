#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

namespace gc::hosting
{
/** Hands one object at a time to the audio thread and takes the previous one
    back only once the audio thread can no longer be using it.

    The audio thread wraps each use in a Reader (two atomic increments and one
    atomic load: no locks, no allocation). exchange() runs on the message
    thread: it publishes the new object, then waits until every block that
    started before the swap has finished (at most one audio block). A block
    that starts after the swap sees the new object. When the device is not
    running nothing is in flight and exchange() returns at once. Readers must
    not overlap: one audio thread (or one test thread) reads at a time, since
    the wait compares counts of started and finished blocks.

    If a block does not finish within the timeout (a hung plug-in), the old
    object is parked instead of returned and freed by the destructor, which
    must run after the audio callback has been removed. */
template <typename T>
class AudioThreadHandoff
{
public:
    AudioThreadHandoff() = default;
    AudioThreadHandoff (const AudioThreadHandoff&) = delete;
    AudioThreadHandoff& operator= (const AudioThreadHandoff&) = delete;

    /** Audio thread: the object for one block. */
    class Reader
    {
    public:
        explicit Reader (AudioThreadHandoff& owner) noexcept : handoff (owner)
        {
            handoff.entered.fetch_add (1, std::memory_order_seq_cst);
            object = handoff.current.load (std::memory_order_seq_cst);
        }

        ~Reader() { handoff.exited.fetch_add (1, std::memory_order_seq_cst); }

        Reader (const Reader&) = delete;
        Reader& operator= (const Reader&) = delete;

        T* get() const noexcept { return object; }
        T* operator->() const noexcept { return object; }
        explicit operator bool() const noexcept { return object != nullptr; }

    private:
        AudioThreadHandoff& handoff;
        T* object = nullptr;
    };

    /** Message thread: installs `next` and returns the previous object, which the
        audio thread no longer uses (nullptr when it had to be parked). */
    std::shared_ptr<T> exchange (std::shared_ptr<T> next,
                                 std::chrono::milliseconds timeout = std::chrono::milliseconds (2000))
    {
        auto previous = std::exchange (owned, std::move (next));
        current.store (owned.get(), std::memory_order_seq_cst);
        if (previous == nullptr)
            return previous;
        const auto target = entered.load (std::memory_order_seq_cst);
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (exited.load (std::memory_order_seq_cst) < target)
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                parked.push_back (std::move (previous));
                return nullptr;
            }
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        return previous;
    }

    /** Message thread: the installed object. */
    T* get() const noexcept { return owned.get(); }
    const std::shared_ptr<T>& shared() const noexcept { return owned; }

private:
    std::shared_ptr<T> owned;
    std::vector<std::shared_ptr<T>> parked;
    std::atomic<T*> current { nullptr };
    std::atomic<std::uint64_t> entered { 0 }, exited { 0 };
};
} // namespace gc::hosting
