// AudioThreadHandoff: the old object outlives every block that started with it.
#include <catch2/catch_test_macros.hpp>

#include "gc/hosting/AudioThreadHandoff.h"

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <thread>

using gc::hosting::AudioThreadHandoff;
using namespace std::chrono_literals;

TEST_CASE ("AudioThreadHandoff: exchange returns the previous object at once when no block runs", "[hosting][handoff]")
{
    AudioThreadHandoff<int> handoff;
    CHECK (handoff.exchange (std::make_shared<int> (1)) == nullptr);
    {
        AudioThreadHandoff<int>::Reader reader (handoff);
        REQUIRE (reader);
        CHECK (*reader.get() == 1);
    }
    const auto previous = handoff.exchange (std::make_shared<int> (2));
    REQUIRE (previous != nullptr);
    CHECK (*previous == 1);
    CHECK (*handoff.get() == 2);
}

TEST_CASE ("AudioThreadHandoff: exchange waits for the block that started with the old object", "[hosting][handoff]")
{
    AudioThreadHandoff<int> handoff;
    handoff.exchange (std::make_shared<int> (1));

    std::atomic<bool> inBlock { false }, release { false };
    std::atomic<int> seen { 0 };
    std::thread audio ([&]
                       {
                           AudioThreadHandoff<int>::Reader reader (handoff);
                           seen = *reader.get();
                           inBlock = true;
                           while (! release)
                               std::this_thread::sleep_for (1ms);
                       });
    while (! inBlock)
        std::this_thread::sleep_for (1ms);

    auto swapped = std::async (std::launch::async, [&] { return handoff.exchange (std::make_shared<int> (2)); });
    CHECK (swapped.wait_for (50ms) == std::future_status::timeout);

    release = true;
    audio.join();
    const auto previous = swapped.get();
    REQUIRE (previous != nullptr);
    CHECK (*previous == 1);
    CHECK (seen == 1);

    // The next block (one audio thread at a time) sees the new object.
    AudioThreadHandoff<int>::Reader next (handoff);
    CHECK (*next.get() == 2);
}

TEST_CASE ("AudioThreadHandoff: a hung block parks the old object instead of freeing it", "[hosting][handoff]")
{
    std::weak_ptr<int> watched;
    std::atomic<bool> release { false }, inBlock { false };
    std::thread audio;
    {
        AudioThreadHandoff<int> handoff;
        auto first = std::make_shared<int> (1);
        watched = first;
        handoff.exchange (std::move (first));

        audio = std::thread ([&]
                             {
                                 AudioThreadHandoff<int>::Reader reader (handoff);
                                 inBlock = true;
                                 while (! release)
                                     std::this_thread::sleep_for (1ms);
                             });
        while (! inBlock)
            std::this_thread::sleep_for (1ms);

        CHECK (handoff.exchange (nullptr, 10ms) == nullptr);
        CHECK_FALSE (watched.expired()); // parked, still alive for the running block
        release = true;
        audio.join();
    }
    CHECK (watched.expired()); // freed with the handoff
}

TEST_CASE ("AudioThreadHandoff: concurrent swaps never free an object in use", "[hosting][handoff]")
{
    struct Probe
    {
        std::atomic<bool> alive { true };
        ~Probe() { alive = false; }
    };

    AudioThreadHandoff<Probe> handoff;
    handoff.exchange (std::make_shared<Probe>());
    std::atomic<bool> stop { false };
    std::atomic<int> deadSeen { 0 }, blocks { 0 };
    std::thread audio ([&]
                       {
                           while (! stop)
                           {
                               AudioThreadHandoff<Probe>::Reader reader (handoff);
                               for (int i = 0; i < 50 && reader; ++i)
                                   if (! reader->alive)
                                       ++deadSeen;
                               ++blocks;
                           }
                       });
    // Let the reader thread run before swapping, so the race is actually exercised
    // even when the scheduler starts it late.
    while (blocks == 0)
        std::this_thread::yield();
    for (int i = 0; i < 2000; ++i)
        handoff.exchange (i % 3 == 0 ? nullptr : std::make_shared<Probe>());
    stop = true;
    audio.join();
    CHECK (deadSeen == 0);
    CHECK (blocks > 0);
}
