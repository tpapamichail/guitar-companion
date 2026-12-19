#include <catch2/catch_test_macros.hpp>

#include "gc/gui/MainComponent.h"

TEST_CASE ("MainComponent starts at the default window size", "[gui]")
{
    gc::gui::MainComponent component;
    CHECK (component.getWidth() == gc::gui::MainComponent::defaultWidth);
    CHECK (component.getHeight() == gc::gui::MainComponent::defaultHeight);
    CHECK (component.getName() == "MainComponent");
}

#include "gc/gui/MainWindow.h"

TEST_CASE ("MainWindow shows a MainComponent and reports close requests", "[gui]")
{
    int closeRequests = 0;
    gc::gui::MainWindow window ([&] { ++closeRequests; });

    CHECK (window.getName() == "Guitar Companion");
    CHECK (dynamic_cast<gc::gui::MainComponent*> (window.getContentComponent()) != nullptr);
    CHECK (window.isResizable());

    window.closeButtonPressed();
    CHECK (closeRequests == 1);
}
