// Headless rendering of components to images/PNG (the base of WP19's
// debug snapshots), in light and dark.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/ArtworkComponent.h"
#include "gc/gui/GcLookAndFeel.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/library/RootComponent.h"
#include "library/GuiTestSupport.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"

namespace
{
struct TempDirectory
{
    juce::File path = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getNonexistentChildFile ("gc-snapshot-test", "", false);
    TempDirectory() { path.createDirectory(); }
    ~TempDirectory() { path.deleteRecursively(); }
};

struct Filled final : juce::Component
{
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::red);
        g.setColour (juce::Colours::blue);
        g.fillRect (getLocalBounds().removeFromRight (getWidth() / 2));
    }
};

struct NoCommands final : gc::gui::CommandHandler
{
    gc::gui::CommandState commandState() const override { return {}; }
    void performCommand (juce::CommandID) override {}
};

bool closeTo (juce::Colour a, juce::Colour b)
{
    return std::abs (a.getRed() - b.getRed()) <= 2 && std::abs (a.getGreen() - b.getGreen()) <= 2
           && std::abs (a.getBlue() - b.getBlue()) <= 2;
}

/** Also keeps a copy for a human to look at when GC_SNAPSHOT_DIR is set. */
void keepForInspection (const juce::File& png)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
    if (dir.isNotEmpty())
        png.copyFileTo (juce::File (dir).getChildFile (png.getFileName()));
}
} // namespace

TEST_CASE ("A component renders to an image at twice its size", "[gui][snapshot]")
{
    Filled component;
    component.setSize (100, 50);
    const auto image = gc::gui::renderSnapshot (component);
    REQUIRE (image.isValid());
    CHECK (image.getWidth() == 200);
    CHECK (image.getHeight() == 100);
    CHECK (image.getPixelAt (10, 50) == juce::Colours::red);
    CHECK (image.getPixelAt (190, 50) == juce::Colours::blue);
    CHECK (gc::gui::renderSnapshot (component, 1.0f).getWidth() == 100);
}

TEST_CASE ("Snapshots are written as PNG files that load back", "[gui][snapshot]")
{
    TempDirectory temp;
    Filled component;
    component.setSize (40, 30);
    const auto file = temp.path.getChildFile ("nested").getChildFile ("filled.png");
    REQUIRE (gc::gui::writePng (gc::gui::renderSnapshot (component), file));
    const auto loaded = juce::ImageFileFormat::loadFrom (file);
    REQUIRE (loaded.isValid());
    CHECK (loaded.getWidth() == 80);
    CHECK (loaded.getPixelAt (5, 5) == juce::Colours::red);
}

TEST_CASE ("The main window renders headless in light and dark", "[gui][snapshot]")
{
    TempDirectory temp;
    gc::gui::ThemeController theme ([] { return false; });
    NoCommands handler;
    gc::gui::CommandRegistry commands (handler);
    gc::test::AppFixture fixture;
    gc::test::FakeDialogs dialogs;
    gc::gui::MainWindow window (commands, std::make_unique<gc::gui::RootComponent> (fixture.app(), dialogs), [] {});
    window.setSize (1100, 720);
    auto& content = *window.getContentComponent();

    const auto files = gc::gui::writeThemedSnapshots (content, theme, temp.path, "main");
    REQUIRE (files.size() == 2);
    CHECK (files[0].getFileName() == "main-light.png");
    CHECK (files[1].getFileName() == "main-dark.png");
    // The theme is restored afterwards.
    CHECK (theme.mode() == gc::gui::AppearanceMode::system);

    const auto light = juce::ImageFileFormat::loadFrom (files[0]);
    const auto dark = juce::ImageFileFormat::loadFrom (files[1]);
    REQUIRE (light.isValid());
    REQUIRE (dark.isValid());
    CHECK (light.getWidth() == content.getWidth() * 2);
    // Bottom-right corner shows the window background of each palette.
    const auto corner = [] (const juce::Image& image) { return image.getPixelAt (image.getWidth() - 4, image.getHeight() - 4); };
    CHECK (closeTo (corner (light), gc::gui::Palette::light().window));
    CHECK (closeTo (corner (dark), gc::gui::Palette::dark().window));
    // Top-left: the sidebar.
    CHECK (closeTo (light.getPixelAt (4, 4), gc::gui::Palette::light().sidebar));
    CHECK (closeTo (dark.getPixelAt (4, 4), gc::gui::Palette::dark().sidebar));
    for (const auto& file : files)
        keepForInspection (file);
}

TEST_CASE ("Artwork shows the image or a placeholder", "[gui][snapshot]")
{
    gc::gui::ThemeController theme ([] { return false; }, false);
    gc::gui::ArtworkComponent artwork;
    artwork.setLookAndFeel (&theme.lookAndFeel());
    artwork.setSize (60, 60);
    CHECK_FALSE (artwork.hasArtwork());
    const auto placeholder = gc::gui::renderSnapshot (artwork, 1.0f);
    const auto centreOfPlaceholder = placeholder.getPixelAt (8, 30);
    CHECK (centreOfPlaceholder.getAlpha() == 255);
    CHECK_FALSE (closeTo (centreOfPlaceholder, juce::Colours::red));
    // Rounded corners stay transparent.
    CHECK (placeholder.getPixelAt (0, 0).getAlpha() < 40);

    TempDirectory temp;
    juce::Image red (juce::Image::RGB, 16, 16, true);
    red.clear (red.getBounds(), juce::Colours::red);
    const auto file = temp.path.getChildFile ("cover.png");
    REQUIRE (gc::gui::writePng (red, file));
    artwork.setImageFile (file);
    CHECK (artwork.hasArtwork());
    CHECK (closeTo (gc::gui::renderSnapshot (artwork, 1.0f).getPixelAt (30, 30), juce::Colours::red));

    artwork.setImageFile (temp.path.getChildFile ("missing.png"));
    CHECK_FALSE (artwork.hasArtwork());
    artwork.setLookAndFeel (nullptr);
}
