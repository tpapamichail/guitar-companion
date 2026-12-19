#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/PracticeWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::gui
{
class SavedLoops;

/** A/B at the playhead, the loop range, save and clear, and the saved loops
    (Swift `LoopControls`). The saved loops open in a call-out. */
class LoopControls final : public juce::Component
{
public:
    static constexpr int preferredHeight = 28;

    explicit LoopControls (app::AppController& controller);
    ~LoopControls() override;

    void refresh();
    int idealWidth() const;
    /** "0:02 – 0:06" with a loop, otherwise "Drag to loop". */
    juce::String statusText() const { return status; }
    /** The call-out's content while it is open. */
    SavedLoops* savedLoopsPopup() const;
    void showSavedLoops();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    app::AppController& app;
    juce::String status;
    juce::TextButton markA, markB;
    practice::IconButton save, clear, saved;
    juce::Rectangle<int> statusArea;
    juce::Component::SafePointer<juce::CallOutBox> callOut;
    juce::Component::SafePointer<SavedLoops> popup;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopControls)
};
} // namespace gc::gui
