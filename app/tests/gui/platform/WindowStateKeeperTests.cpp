// WP18: the main window's size and position persist in settings.json.
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/platform/WindowStateKeeper.h"

namespace
{
struct Fixture
{
    juce::File directory = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("gc-window-state-" + juce::Uuid().toString());
    Fixture() { directory.createDirectory(); }
    ~Fixture() { directory.deleteRecursively(); }
    juce::File file() const { return directory.getChildFile ("settings.json"); }
};

/** A window that is never shown (no peer), like the main window before setVisible. */
std::unique_ptr<juce::DocumentWindow> makeWindow()
{
    auto window = std::make_unique<juce::DocumentWindow> ("Test", juce::Colours::black,
                                                          juce::DocumentWindow::allButtons, false);
    window->setResizable (true, false);
    window->setBounds (100, 100, 900, 600);
    return window;
}

juce::Rectangle<int> mainDisplay()
{
    return juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.getLargestIntegerWithin();
}
} // namespace

TEST_CASE ("A window without a stored state keeps its bounds", "[platform][window-state]")
{
    Fixture f;
    gc::persist::SettingsStore store (f.file());
    auto window = makeWindow();
    {
        gc::gui::platform::WindowStateKeeper keeper (*window, store, "mainWindow");
        CHECK_FALSE (keeper.restored());
        CHECK (window->getBounds() == juce::Rectangle<int> (100, 100, 900, 600));
    }
    // Destroying the keeper saves the state it found.
    CHECK (store.getString ("mainWindow") == window->getBounds().toString()); // hidden: JUCE tracks only shown windows
}

TEST_CASE ("Moving or resizing a window saves its state after a delay", "[platform][window-state]")
{
    Fixture f;
    gc::persist::SettingsStore store (f.file());
    auto window = makeWindow();
    gc::gui::platform::WindowStateKeeper keeper (*window, store, "mainWindow");
    const auto display = mainDisplay();
    const juce::Rectangle<int> moved (display.getX() + 40, display.getY() + 30, 820, 540);

    window->setBounds (moved);
    CHECK (keeper.savePending());
    CHECK_FALSE (store.contains ("mainWindow"));

    keeper.save();
    CHECK (store.getString ("mainWindow") == window->getBounds().toString()); // hidden: JUCE tracks only shown windows

    SECTION ("the next launch restores it")
    {
        gc::persist::SettingsStore reopened (f.file());
        auto next = makeWindow();
        gc::gui::platform::WindowStateKeeper restoring (*next, reopened, "mainWindow");
        CHECK (restoring.restored());
        CHECK (next->getBounds().toString() == moved.toString());
    }
}

TEST_CASE ("A stored state that is not a window state is ignored", "[platform][window-state]")
{
    Fixture f;
    gc::persist::SettingsStore store (f.file());
    store.set ("mainWindow", "nonsense");
    auto window = makeWindow();
    gc::gui::platform::WindowStateKeeper keeper (*window, store, "mainWindow");
    CHECK_FALSE (keeper.restored());
    CHECK (window->getBounds() == juce::Rectangle<int> (100, 100, 900, 600));
}

TEST_CASE ("A window stored off screen comes back onto a display", "[platform][window-state]")
{
    Fixture f;
    gc::persist::SettingsStore store (f.file());
    const auto everything = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
    const auto offScreen = juce::String (everything.getRight() + 5000) + " "
                           + juce::String (everything.getBottom() + 5000) + " 900 600";
    store.set ("mainWindow", offScreen.toStdString());
    auto window = makeWindow();
    gc::gui::platform::WindowStateKeeper keeper (*window, store, "mainWindow");
    CHECK (keeper.restored());
    CHECK (everything.intersects (window->getBounds()));
    CHECK (window->getWidth() == 900);
}
