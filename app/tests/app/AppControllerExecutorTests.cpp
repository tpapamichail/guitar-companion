// The app's executor: blocking work on a thread pool, results on the message thread.
#include <catch2/catch_test_macros.hpp>

#include "gc/app/AppControllerSupport.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <thread>

TEST_CASE ("ThreadPoolExecutor: background work runs off the message thread and can be waited for", "[app][executor]")
{
    gc::app::ThreadPoolExecutor executor (2);
    REQUIRE (juce::MessageManager::getInstance()->isThisTheMessageThread());

    std::atomic<int> finished { 0 };
    std::atomic<bool> anyOnMessageThread { false };
    for (int i = 0; i < 4; ++i)
        executor.background ([&] {
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                anyOnMessageThread = true;
            std::this_thread::sleep_for (std::chrono::milliseconds (20));
            ++finished;
        });
    executor.waitForBackgroundWork();

    CHECK (finished == 4);
    CHECK_FALSE (anyOnMessageThread);
}
