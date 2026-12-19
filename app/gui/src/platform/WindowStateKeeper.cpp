#include "gc/gui/platform/WindowStateKeeper.h"

namespace gc::gui::platform
{
WindowStateKeeper::WindowStateKeeper (juce::ResizableWindow& w, persist::SettingsStore& s, std::string k, int saveDelayMs)
    : window (w), settings (s), key (std::move (k)), delay (saveDelayMs)
{
    if (const auto stored = settings.getString (key))
        didRestore = window.restoreWindowStateFromString (*stored);
    window.addComponentListener (this);
}

WindowStateKeeper::~WindowStateKeeper()
{
    window.removeComponentListener (this);
    stopTimer();
    save();
}

void WindowStateKeeper::save()
{
    stopTimer();
    // JUCE tracks the non-full-screen bounds only while a window shows; a
    // hidden window's state is its bounds.
    const auto state = window.isShowing() ? window.getWindowStateAsString() : window.getBounds().toString();
    if (state.isEmpty() || settings.getString (key) == std::optional<juce::String> (state))
        return;
    try
    {
        settings.set (key, state.toStdString());
    }
    catch (const std::exception&)
    {
        // Not fatal: the window opens at its default place next time.
    }
}

void WindowStateKeeper::componentMovedOrResized (juce::Component&, bool, bool) { startTimer (delay); }
} // namespace gc::gui::platform
