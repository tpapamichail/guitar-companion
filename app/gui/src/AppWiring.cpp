#include "gc/gui/AppWiring.h"

#include "gc/gui/DebugFlags.h"
#include "gc/gui/library/Statistics.h"
#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/lyrics/PracticeDisplay.h"
#include "gc/gui/mixer/Mixer.h"
#include "gc/gui/mixer/TransportBar.h"
#include "gc/gui/practice/PracticeView.h"
#include "gc/gui/studio/StudioRuntime.h"
#include "gc/gui/studio/TakesView.h"
#include "gc/hosting/PluginScanProcess.h"
#include "gc/worker/WorkerLocator.h"

namespace gc::gui
{
bool allowsAnotherInstance (const juce::StringArray& arguments)
{
    if (arguments.contains (hosting::PluginScanProcess::flag))
        return true;
    return DebugFlags::parse (arguments).isActive();
}

std::function<void (std::function<void (bool)>)> makeMicrophoneRequest (const DebugFlags& flags,
                                                                     platform::MicrophoneAccessSystem system)
{
#if GC_DEBUG_AUTOMATION
    if (flags.root && (flags.shortcutTest || flags.importAudio || flags.snapshotDir))
        return [] (std::function<void (bool)> done) { done (true); };
#else
    juce::ignoreUnused (flags);
#endif
    return [access = std::move (system)] (std::function<void (bool)> done) {
        platform::requestMicrophoneAccess (std::move (done), access);
    };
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
namespace
{
/** Hosts a view whose height depends on the width under the ViewSlots
    contract: the host sets the width, this sets its own height. */
class FollowsHeight : public juce::Component
{
public:
    void fit()
    {
        if (content == nullptr || ! heightFor)
            return;
        const auto height = heightFor (getWidth() > 0 ? getWidth() : 930);
        if (height != getHeight())
            setSize (getWidth(), height);
    }

    void resized() override
    {
        if (content != nullptr)
            content->setBounds (getLocalBounds());
        fit();
    }

protected:
    void mount (juce::Component& view, std::function<int (int)> height)
    {
        content = &view;
        heightFor = std::move (height);
        setName (view.getName());
        addAndMakeVisible (view);
        setSize (930, heightFor (930));
    }

private:
    juce::Component* content = nullptr;
    std::function<int (int)> heightFor;
};

/** WP15's practice view with WP16's practice display at its top. The lyrics
    editor is the shell's sheet (ViewSlots::lyricsEditor), not a window. */
class MountedPractice final : public FollowsHeight
{
public:
    explicit MountedPractice (app::AppController& app) : display (app), view (app)
    {
        display.presentEditor = [] (bool) {};
        display.onPreferredHeightChanged = [this] { view.refresh(); };
        view.setDisplayComponent (&display, [this] (int width) { return display.preferredHeight (width); });
        view.onPreferredHeightChanged = [this] { fit(); };
        mount (view, [this] (int width) { return view.preferredHeight (width); });
    }

private:
    PracticeDisplay display; // declared first: the view lets go of it before it is destroyed
    PracticeView view;
};

class MountedMixer final : public FollowsHeight
{
public:
    explicit MountedMixer (app::AppController& app) : mixer (app)
    {
        mixer.onPreferredHeightChanged = [this] { fit(); };
        mount (mixer, [this] (int width) { return mixer.preferredHeight (width); });
    }

private:
    Mixer mixer;
};
} // namespace

ViewSlots makeAppViewSlots (CommandRegistry* commands, StudioRuntime* studio, std::function<void()> showSettings)
{
    ViewSlots slots;
    slots.practice = [] (app::AppController& app, const Uuid&) -> std::unique_ptr<juce::Component> {
        return std::make_unique<MountedPractice> (app);
    };
    slots.mixer = [] (app::AppController& app, const Uuid&) -> std::unique_ptr<juce::Component> {
        return std::make_unique<MountedMixer> (app);
    };
    slots.transportBar = [commands] (app::AppController& app) -> std::unique_ptr<juce::Component> {
        return std::make_unique<TransportBar> (app, commands);
    };
    slots.statistics = [] (app::AppController& app) -> std::unique_ptr<juce::Component> {
        return std::make_unique<StatisticsView> (app);
    };
    slots.lyricsEditor = [] (app::AppController& app, const Uuid& songID) -> std::unique_ptr<juce::Component> {
        const auto song = app.song (songID);
        return song ? std::make_unique<LyricsEditor> (app, *song) : nullptr;
    };
    if (studio != nullptr)
    {
        slots.takes = [studio] (app::AppController& app, const Uuid& songID) -> std::unique_ptr<juce::Component> {
            auto takes = std::make_unique<TakesView> (app, studio->studio(), songID); // sizes itself
            takes->setSize (930, takes->preferredHeight());
            return takes;
        };
        slots.showGuitarWindow = [studio] { studio->showGuitarWindow(); };
    }
    slots.showSettings = std::move (showSettings);
    return slots;
}
} // namespace gc::gui
