// The takes card (Swift TakesView, RecordButton) on a StudioController with fake audio.
#include <catch2/catch_test_macros.hpp>

#include "StudioUiTestSupport.h"
#include "app/StudioTestSupport.h"

#include "gc/gui/studio/TakesView.h"

using gc::test::child;
using gc::test::click;

namespace
{
/** A song with stems and one recorded take (file included), loaded. */
struct TakesFixture : gc::test::StudioFixture
{
    gc::Song song = loadedSong();

    gc::Take addTake (const std::string& name)
    {
        gc::Take take;
        take.id = gc::Uuid::random();
        take.name = name;
        take.fileName = gc::LibraryManager::relativeTakePath (take.id);
        take.date = clock;
        take.start = 1;
        take.end = 5;
        take.rate = 1;
        gc::test::writeSignal (paths.songDirectory (song.id).getChildFile (take.fileName), 6, [] (int) { return 0.0f; });
        auto current = *app().song (song.id);
        current.takes.push_back (take);
        app().save (current);
        return take;
    }
};
} // namespace

TEST_CASE ("RecordButton: disabled with the reason until a song is loaded, then records and stops", "[gui][studio][takes-view]")
{
    gc::test::StudioFixture f;
    gc::gui::RecordButton button (*f.studio);
    CHECK (button.getButtonText() == "Record");
    CHECK_FALSE (button.isEnabled());
    CHECK (button.getTooltip() == "Open a song with stems first.");

    f.loadedSong();
    CHECK (button.isEnabled());
    CHECK (button.getTooltip() == "Record a take (R)");
    click (button);
    CHECK (f.studio->isRecording());
    CHECK (button.getButtonText() == "Stop Recording");
    CHECK (button.isEnabled());
    click (button);
    CHECK_FALSE (f.studio->isRecording());
    f.executor.drain();
}

TEST_CASE ("TakesView: the header counts the takes; expanded it lists them or explains", "[gui][studio][takes-view]")
{
    TakesFixture f;
    gc::gui::TakesView view (f.app(), *f.studio, f.song.id);
    view.setSize (700, view.preferredHeight());
    CHECK (child<juce::Button> (view, "takesHeader").getButtonText() == "Takes");
    CHECK (child<juce::Label> (view, "takeCount").getText() == "0");
    CHECK_FALSE (view.isExpanded());
    const auto collapsed = view.preferredHeight();

    click (child<juce::Button> (view, "takesHeader"));
    CHECK (view.isExpanded());
    CHECK (child<juce::Label> (view, "takesEmpty").isVisible());
    CHECK (child<juce::Label> (view, "takesEmpty").getText().startsWith ("Record yourself playing along."));
    CHECK (view.preferredHeight() > collapsed);

    click (child<juce::Button> (view, "takesHeader"));
    const auto take = f.addTake ("Take 1");
    CHECK (view.isExpanded()); // a new take opens the list
    CHECK (child<juce::Label> (view, "takeCount").getText() == "1");
    CHECK_FALSE (child<juce::Label> (view, "takesEmpty").isVisible());
    CHECK (child<juce::Label> (view, "takeName." + juce::String (take.id.lowerString())).getText() == "Take 1");
    CHECK (child<juce::Label> (view, "takeDetails." + juce::String (take.id.lowerString())).getText().startsWith (
        juce::String::fromUTF8 ("0:01\xe2\x80\x93" "0:05 \xc2\xb7 100% \xc2\xb7 ")));
}

TEST_CASE ("TakesView: mute, volume, rename and delete edit the take", "[gui][studio][takes-view]")
{
    TakesFixture f;
    const auto take = f.addTake ("Take 1");
    gc::gui::TakesView view (f.app(), *f.studio, f.song.id);
    view.setExpanded (true);
    view.setSize (700, view.preferredHeight());
    const auto id = juce::String (take.id.lowerString());

    auto& mute = child<juce::Button> (view, "takeMute." + id);
    CHECK (mute.getTooltip() == "Mute");
    click (mute);
    CHECK (f.app().song (f.song.id)->takes[0].isMuted);
    CHECK (child<juce::Button> (view, "takeMute." + id).getTooltip() == "Unmute");

    auto& volume = child<juce::Slider> (view, "takeVolume." + id);
    CHECK (volume.getMaximum() == 1.5);
    volume.setValue (0.5, juce::sendNotificationSync);
    CHECK (f.app().song (f.song.id)->takes[0].volume == 0.5f);

    view.rename (take.id, "  Solo  ");
    CHECK (f.app().song (f.song.id)->takes[0].name == "Solo");
    view.rename (take.id, "   ");
    CHECK (f.app().song (f.song.id)->takes[0].name == "Solo");
    CHECK (child<juce::Label> (view, "takeName." + id).getText() == "Solo");

    view.remove (take.id);
    CHECK (f.app().song (f.song.id)->takes.empty());
    CHECK (child<juce::Label> (view, "takeCount").getText() == "0");
}

TEST_CASE ("TakesView: a progress hint shows while a take is being saved", "[gui][studio][takes-view]")
{
    TakesFixture f;
    gc::gui::TakesView view (f.app(), *f.studio, f.song.id);
    view.setSize (700, view.preferredHeight());
    CHECK_FALSE (child<juce::Label> (view, "takeSaving").isVisible());
    f.studio->toggleRecording();
    f.audio.capture (f.audio.clock, 4800, [] (juce::int64) { return 0.1f; });
    f.studio->toggleRecording();
    CHECK (child<juce::Label> (view, "takeSaving").isVisible());
    f.executor.drain();
    CHECK_FALSE (child<juce::Label> (view, "takeSaving").isVisible());
    CHECK (child<juce::Label> (view, "takeCount").getText() == "1");
    CHECK (view.isExpanded());
}
