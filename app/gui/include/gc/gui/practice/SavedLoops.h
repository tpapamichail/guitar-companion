#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/practice/PracticeWidgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace gc::gui
{
/** The loaded song's saved loops (Swift `SavedLoopsView`): activate, rename
    in place, delete. Shown in a call-out from `LoopControls`. */
class SavedLoops final : public juce::Component
{
public:
    static constexpr int rowHeight = 32;

    explicit SavedLoops (app::AppController& controller);
    ~SavedLoops() override;

    /** Rebuilds the rows from the controller (keeps a rename in progress). */
    void refresh();
    int preferredHeight() const;
    int rowCount() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Row;

    std::optional<Song> currentSong() const;

    app::AppController& app;
    std::vector<std::unique_ptr<Row>> rows;
    int count = 0;
    std::optional<Uuid> editing;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SavedLoops)
};
} // namespace gc::gui
