#include "gc/app/AppControllerSupport.h"

#include <juce_events/juce_events.h>

namespace gc::app
{
ThreadPoolExecutor::ThreadPoolExecutor (int threads) : pool (threads) {}

ThreadPoolExecutor::~ThreadPoolExecutor() { waitForBackgroundWork(); }

void ThreadPoolExecutor::background (std::function<void()> work) { pool.addJob (std::move (work)); }

void ThreadPoolExecutor::post (std::function<void()> work) { juce::MessageManager::callAsync (std::move (work)); }

void ThreadPoolExecutor::postAfter (int milliseconds, std::function<void()> work)
{
    juce::Timer::callAfterDelay (milliseconds, std::move (work));
}

void ThreadPoolExecutor::waitForBackgroundWork()
{
    while (pool.getNumJobs() > 0)
        juce::Thread::sleep (2);
}
} // namespace gc::app
