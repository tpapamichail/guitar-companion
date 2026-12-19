#include "library/GuiTestSupport.h"
#include "gc/gui/CommandRegistry.h"
#include "gc/gui/MainWindow.h"
#include "gc/gui/library/RootComponent.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
struct NoCommands final : gc::gui::CommandHandler
{
    gc::gui::CommandState commandState() const override { return {}; }
    void performCommand (juce::CommandID) override {}
};
} // namespace

TEST_CASE ("The root component starts at the default window size", "[gui]")
{
    gc::test::AppFixture fixture;
    gc::test::FakeDialogs dialogs;
    gc::gui::RootComponent root (fixture.app(), dialogs);
    CHECK (root.getWidth() == gc::gui::RootComponent::defaultWidth);
    CHECK (root.getHeight() == gc::gui::RootComponent::defaultHeight);
    CHECK (root.getName() == "RootComponent");
}

TEST_CASE ("MainWindow shows its content and reports close requests", "[gui]")
{
    int closeRequests = 0;
    NoCommands handler;
    gc::gui::CommandRegistry commands (handler);
    auto content = std::make_unique<juce::Component> ("content");
    content->setSize (900, 600);
    auto* raw = content.get();
    gc::gui::MainWindow window (commands, std::move (content), [&] { ++closeRequests; });

    CHECK (window.getName() == "Guitar Companion");
    CHECK (window.getContentComponent() == raw);
    CHECK (raw->getWidth() == 900);
    CHECK (window.isResizable());

    window.closeButtonPressed();
    CHECK (closeRequests == 1);
}
