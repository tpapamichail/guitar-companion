// Renders the practice view, mixer and transport bar with a real controller
// on a temporary library (light/dark, English/Greek, narrow, focus mode).
// Set GC_SNAPSHOT_DIR to keep the PNGs for inspection.
#include <catch2/catch_test_macros.hpp>

#include "PracticeTestSupport.h"
#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/mixer/Mixer.h"
#include "gc/gui/mixer/TransportBar.h"
#include "gc/gui/practice/PracticeView.h"
#include "gc/gui/practice/SavedLoops.h"

using namespace gc;
using namespace gc::test;

namespace
{
/** The song detail's practice column as WP14 mounts it: practice view, mixer,
    and the transport bar along the bottom. */
struct PracticeColumn final : juce::Component
{
    explicit PracticeColumn (app::AppController& app) : practice (app), mixer (app), transport (app)
    {
        addAndMakeVisible (practice);
        addAndMakeVisible (mixer);
        addAndMakeVisible (transport);
    }

    int heightFor (int width) const
    {
        const auto inner = width - 2 * 18;
        return 18 + practice.preferredHeight (inner) + 14 + mixer.preferredHeight (inner) + 18
               + gc::gui::TransportBar::preferredHeight;
    }

    void paint (juce::Graphics& g) override { g.fillAll (gc::gui::Theme::colour (*this, gc::gui::windowBackgroundColourId)); }

    void resized() override
    {
        auto bounds = getLocalBounds();
        transport.setBounds (bounds.removeFromBottom (gc::gui::TransportBar::preferredHeight));
        bounds.reduce (18, 18);
        practice.setBounds (bounds.removeFromTop (practice.preferredHeight (bounds.getWidth())));
        bounds.removeFromTop (14);
        mixer.setBounds (bounds.removeFromTop (mixer.preferredHeight (bounds.getWidth())));
    }

    gc::gui::PracticeView practice;
    gc::gui::Mixer mixer;
    gc::gui::TransportBar transport;
};

SongAnalysis snapshotAnalysis()
{
    auto analysis = fixtureAnalysis (96);
    analysis.chords.push_back ({ 6.0, 7.0, Chord (7, Chord::Quality::dominantSeventh), 0.7 });
    analysis.chords.push_back ({ 7.0, 8.0, Chord (9, Chord::Quality::minor), 0.2 });
    return analysis;
}

void prepare (LoadedSongFixture& f)
{
    f.app().setLoop (loop (1.0, 3.5));
    f.app().saveCurrentLoop();
    f.app().updateMixer ([] (MixerState& m) {
        m[StemKind::drums].isMuted = true;
        m[StemKind::bass].volume = 0.6f;
        m[StemKind::piano].pan = -0.4f;
    });
    f.app().saveCurrentMix();
    f.app().setRate (0.9f);
    f.app().setMetronome (true);
    f.app().seek (2.4);
}

/** Switches the shared language for a scope (restored even when a check fails). */
struct LanguageScope
{
    explicit LanguageScope (const juce::String& code) { gc::Localization::shared().setLanguage (code); }
    ~LanguageScope() { gc::Localization::shared().setLanguage ("en"); }
};

void render (juce::Component& component, gc::gui::ThemeController& theme, const juce::String& name)
{
    const auto files = gc::gui::writeThemedSnapshots (component, theme, snapshotDirectory(), name);
    REQUIRE (files.size() == 2);
    for (const auto& file : files)
    {
        const auto image = juce::ImageFileFormat::loadFrom (file);
        REQUIRE (image.isValid());
        CHECK (image.getWidth() == component.getWidth() * 2);
    }
}
} // namespace

TEST_CASE ("Practice view, mixer and transport render in light and dark, English and Greek", "[gui][snapshot][practice]")
{
    gc::gui::ThemeController theme ([] { return false; });
    gc::gui::loadBundledTranslations (gc::Localization::shared());
    LoadedSongFixture f ({ StemKind::vocals, StemKind::drums, StemKind::bass, StemKind::guitar, StemKind::piano, StemKind::other },
                         8, snapshotAnalysis(), true);
    prepare (f);

    PracticeColumn column (f.app());
    column.setSize (930, column.heightFor (930));
    render (column, theme, "wp15-practice-en");

    // The panel behind the waveform uses the palette's panel colour.
    const auto light = gc::gui::renderSnapshot (column, 1.0f);
    const auto panel = light.getPixelAt (column.practice.getX() + 4, column.practice.getY() + 40);
    CHECK (panel == gc::gui::Palette::light().panel);

    {
        const LanguageScope greek ("el");
        column.setSize (930, column.heightFor (930));
        column.resized();
        render (column, theme, "wp15-practice-el");

        column.setSize (560, column.heightFor (560));
        column.resized();
        render (column, theme, "wp15-practice-el-narrow");
    }

    column.setSize (560, column.heightFor (560));
    column.resized();
    render (column, theme, "wp15-practice-en-narrow");
}

TEST_CASE ("Focus mode renders the practice view larger with the mixer collapsed", "[gui][snapshot][practice]")
{
    gc::gui::ThemeController theme ([] { return false; });
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 8, snapshotAnalysis(), true);
    prepare (f);
    f.app().setFocusMode (true);

    PracticeColumn column (f.app());
    CHECK_FALSE (column.mixer.isExpanded());
    column.setSize (1250, column.heightFor (1250));
    render (column, theme, "wp15-focus");
}

TEST_CASE ("The saved loops call-out content renders", "[gui][snapshot][practice]")
{
    gc::gui::ThemeController theme ([] { return false; });
    LoadedSongFixture f ({ StemKind::vocals, StemKind::instrumental }, 8, snapshotAnalysis());
    prepare (f);
    f.app().setLoop (loop (4, 6));
    f.app().saveCurrentLoop();
    gc::gui::SavedLoops list (f.app());
    list.setSize (380, list.preferredHeight());
    render (list, theme, "wp15-saved-loops");
}
