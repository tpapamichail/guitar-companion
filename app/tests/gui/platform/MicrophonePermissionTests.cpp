// WP18: the microphone permission request behind StudioController's
// requestMicrophone hook (Swift StudioModel.microphoneAccess).
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "gc/gui/platform/MicrophonePermission.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <thread>
#include <vector>

using gc::gui::platform::MicrophoneAuthorization;

namespace
{
struct FakeSystem
{
    MicrophoneAuthorization state = MicrophoneAuthorization::notDetermined;
    int prompts = 0;
    std::function<void (bool)> pendingAnswer;
    std::vector<std::function<void()>> messageQueue;

    gc::gui::platform::MicrophoneAccessSystem system()
    {
        return { [this] { return state; },
                 [this] (std::function<void (bool)> answer) {
                     ++prompts;
                     pendingAnswer = std::move (answer);
                 },
                 [this] (std::function<void()> work) { messageQueue.push_back (std::move (work)); } };
    }

    void runMessages()
    {
        auto queue = std::move (messageQueue);
        messageQueue.clear();
        for (auto& work : queue)
            work();
    }
};
} // namespace

TEST_CASE ("Microphone access already granted answers at once", "[platform][microphone]")
{
    FakeSystem fake;
    fake.state = MicrophoneAuthorization::authorized;
    std::optional<bool> answer;
    gc::gui::platform::requestMicrophoneAccess ([&] (bool granted) { answer = granted; }, fake.system());
    CHECK (answer == true);
    CHECK (fake.prompts == 0);
}

TEST_CASE ("Denied microphone access answers no without a prompt", "[platform][microphone]")
{
    FakeSystem fake;
    fake.state = MicrophoneAuthorization::denied;
    std::optional<bool> answer;
    gc::gui::platform::requestMicrophoneAccess ([&] (bool granted) { answer = granted; }, fake.system());
    CHECK (answer == false);
    CHECK (fake.prompts == 0);
}

TEST_CASE ("An undecided microphone prompts and answers on the message thread", "[platform][microphone]")
{
    const bool userAllows = GENERATE (true, false);
    FakeSystem fake;
    std::optional<bool> answer;
    gc::gui::platform::requestMicrophoneAccess ([&] (bool granted) { answer = granted; }, fake.system());
    REQUIRE (fake.prompts == 1);
    CHECK_FALSE (answer.has_value());

    // The OS answers on one of its own threads.
    std::thread os ([&] { fake.pendingAnswer (userAllows); });
    os.join();
    CHECK_FALSE (answer.has_value()); // not on the OS thread
    fake.runMessages();
    CHECK (answer == userAllows);
}

TEST_CASE ("The system microphone access is complete on every OS", "[platform][microphone]")
{
    const auto system = gc::gui::platform::systemMicrophoneAccess();
    CHECK (system.status != nullptr);
    CHECK (system.request != nullptr);
    CHECK (system.post != nullptr);
#if ! JUCE_MAC
    CHECK (system.status() == MicrophoneAuthorization::authorized);
#endif
}
