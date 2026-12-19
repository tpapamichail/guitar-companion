// WaveformView: click to seek, drag to loop, drag an edge to move it.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "PracticeTestSupport.h"
#include "gc/gui/practice/WaveformView.h"

using namespace gc;
using namespace gc::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("WaveformView: a click seeks to that point of the song", "[gui][practice][waveform]")
{
    LoadedSongFixture f; // 6 s
    gc::gui::WaveformView view (f.app());
    view.setSize (600, 116);

    drag (view, { 300, 50 }, { 301, 52 }); // less than 3 points: still a click

    CHECK_THAT (f.app().currentTime(), WithinAbs (3.0, 0.02));
    CHECK_FALSE (f.app().loop().has_value());
}

TEST_CASE ("WaveformView: dragging a range sets the loop and seeks to its start", "[gui][practice][waveform]")
{
    LoadedSongFixture f;
    gc::gui::WaveformView view (f.app());
    view.setSize (600, 116);

    view.mouseDown (mouseEvent (view, { 400, 50 }, { 400, 50 }, false));
    view.mouseDrag (mouseEvent (view, { 100, 50 }, { 400, 50 }, true));
    // While dragging only the preview changes.
    REQUIRE (view.displayedRegion().has_value());
    CHECK_THAT (view.displayedRegion()->start(), WithinAbs (1.0, 1e-6));
    CHECK_THAT (view.displayedRegion()->end(), WithinAbs (4.0, 1e-6));
    CHECK_FALSE (f.app().loop().has_value());

    view.mouseUp (mouseEvent (view, { 100, 50 }, { 400, 50 }, true));
    REQUIRE (f.app().loop().has_value());
    CHECK_THAT (f.app().loop()->start(), WithinAbs (1.0, 1e-6));
    CHECK_THAT (f.app().loop()->end(), WithinAbs (4.0, 1e-6));
    CHECK_THAT (f.app().currentTime(), WithinAbs (1.0, 0.02));
    CHECK (view.displayedRegion() == f.app().loop());
}

TEST_CASE ("WaveformView: dragging near a loop edge moves that edge", "[gui][practice][waveform]")
{
    LoadedSongFixture f;
    gc::gui::WaveformView view (f.app());
    view.setSize (600, 116);
    f.app().setLoop (loop (1, 4)); // edges at x = 100 and x = 400

    drag (view, { 395, 60 }, { 500, 60 });

    REQUIRE (f.app().loop().has_value());
    CHECK_THAT (f.app().loop()->start(), WithinAbs (1.0, 1e-6));
    CHECK_THAT (f.app().loop()->end(), WithinAbs (5.0, 1e-6));
    CHECK_THAT (f.app().currentTime(), WithinAbs (1.0, 0.02));
}

TEST_CASE ("WaveformView: a drag too short for a loop changes nothing", "[gui][practice][waveform]")
{
    LoadedSongFixture f;
    gc::gui::WaveformView view (f.app());
    view.setSize (600, 116);
    f.app().seek (2);

    drag (view, { 300, 50 }, { 310, 50 }); // 0.1 s

    CHECK_FALSE (f.app().loop().has_value());
    CHECK_FALSE (view.displayedRegion().has_value());
    CHECK_THAT (f.app().currentTime(), WithinAbs (2.0, 0.02));
}

TEST_CASE ("WaveformView: explains the gestures in its tooltip", "[gui][practice][waveform]")
{
    LoadedSongFixture f;
    gc::gui::WaveformView view (f.app());
    CHECK (view.getTooltip() == gc::tr ("Drag a range to loop. Drag either handle to adjust it."));
}
