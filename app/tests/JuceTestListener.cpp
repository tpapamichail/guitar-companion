// Keeps one JUCE GUI initialiser (MessageManager, desktop) alive for the whole
// test run, so tests never need their own ScopedJuceInitialiser_GUI and code
// that requires a MessageManager behaves as it does in the app.
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace
{
class JuceTestListener final : public Catch::EventListenerBase
{
public:
    using EventListenerBase::EventListenerBase;

    void testRunStarting (const Catch::TestRunInfo&) override
    {
        juce = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
    }

    void testRunEnded (const Catch::TestRunStats&) override { juce.reset(); }

private:
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juce;
};
} // namespace

CATCH_REGISTER_LISTENER (JuceTestListener)
