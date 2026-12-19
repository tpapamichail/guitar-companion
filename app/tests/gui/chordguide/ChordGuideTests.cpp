// ChordGuideView: cue → panels, layout choice and the controller wiring
// (Views/ChordGuideView.swift).
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/practice/ChordGuide.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

namespace
{
ChordGuide cue()
{
    ChordGuide c;
    c.current = ChordGuide::Entry { Chord (0, Chord::Quality::major), true };
    c.next = ChordGuide::Entry { Chord (7, Chord::Quality::dominantSeventh), false };
    c.secondsRemaining = 1.23;
    c.progress = 0.4;
    c.isOnset = true;
    return c;
}
} // namespace

TEST_CASE ("Chord guide model: names, titles, countdown and the onset flash", "[gui][chordguide]")
{
    ScopedLanguage english ("en");
    const auto m = ChordGuideViewModel::make (cue(), true, "en");
    CHECK (m.current.title == "Now");
    CHECK (m.current.name == juce::String::fromUTF8 ("≈C"));
    CHECK (m.current.present);
    REQUIRE (m.current.shape.has_value());
    CHECK (*m.current.shape == guitarShape (Chord (0, Chord::Quality::major)));
    CHECK (m.next.title == "Next");
    CHECK (m.next.name == "G7");
    CHECK_FALSE (m.current.reading.has_value());
    REQUIRE (m.remaining.has_value());
    CHECK (*m.remaining == "In 1.3 s"); // rounded up to a tenth
    CHECK (m.progress == 0.4);
    CHECK (m.hit);
    CHECK_FALSE (m.countIn);

    CHECK_FALSE (ChordGuideViewModel::make (cue(), false, "en").hit); // paused: no flash
}

TEST_CASE ("Chord guide model: count-in, rests and no countdown", "[gui][chordguide]")
{
    ScopedLanguage english ("en");
    ChordGuide c;
    c.isCountingIn = true;
    const auto m = ChordGuideViewModel::make (c, true, "en");
    CHECK (m.current.title == "Count-in");
    CHECK (m.current.name == juce::String::fromUTF8 ("–"));
    CHECK_FALSE (m.current.present);
    CHECK_FALSE (m.current.shape.has_value());
    CHECK_FALSE (m.next.present);
    CHECK_FALSE (m.remaining.has_value());
    CHECK (m.countIn);
}

TEST_CASE ("Chord guide model: Greek shows the solfège reading and a decimal comma", "[gui][chordguide]")
{
    ScopedLanguage greek ("el");
    const auto m = ChordGuideViewModel::make (cue(), true, "el");
    CHECK (m.current.title == juce::String::fromUTF8 ("Τώρα"));
    REQUIRE (m.current.reading.has_value());
    CHECK (*m.current.reading == juce::String::fromUTF8 (Chord (0, Chord::Quality::major).secondaryName ("el")->c_str()));
    REQUIRE (m.next.reading.has_value());
    CHECK (*m.next.reading == juce::String::fromUTF8 ("σολ 7"));
    CHECK (*m.remaining == juce::String::fromUTF8 ("Σε 1,3 δευτ."));
}

TEST_CASE ("Chord guide layout: large in focus mode when it fits, stacked when narrow", "[gui][chordguide]")
{
    using L = ChordGuideView::Layout;
    CHECK (ChordGuideView::chooseLayout (1200, true) == L::large);
    CHECK (ChordGuideView::chooseLayout (1200, false) == L::regular);
    CHECK (ChordGuideView::chooseLayout (ChordGuideView::requiredWidth (L::large) - 1, true) == L::regular);
    CHECK (ChordGuideView::chooseLayout (ChordGuideView::requiredWidth (L::regular), false) == L::regular);
    CHECK (ChordGuideView::chooseLayout (ChordGuideView::requiredWidth (L::regular) - 1, false) == L::stacked);
    CHECK (ChordGuideView::chooseLayout (200, true) == L::stacked);
    CHECK (ChordGuideView::requiredWidth (L::large) > ChordGuideView::requiredWidth (L::regular));
    CHECK (ChordGuideView::requiredWidth (L::regular) > ChordGuideView::requiredWidth (L::stacked));
}

TEST_CASE ("Chord guide follows the playhead, the transposition and focus mode", "[gui][chordguide]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    ChordGuideView view (f.app());
    view.setSize (900, view.preferredHeight (900));
    CHECK (view.layout() == ChordGuideView::Layout::regular);

    f.app().seek (2.5); // F (2–4 s), then G7
    view.refresh();
    CHECK (view.model().current.name == "F");
    CHECK (view.model().next.name == "G7");
    CHECK (view.currentDiagram().shape() == guitarShape (Chord (5, Chord::Quality::major)));
    CHECK (view.nextDiagram().shape() == guitarShape (Chord (7, Chord::Quality::dominantSeventh)));
    CHECK (view.currentDiagram().isVisible());

    f.app().setPitch (2);
    view.refresh();
    CHECK (view.model().current.name == "G");

    const auto regularHeight = view.preferredHeight (1200);
    f.app().setFocusMode (true);
    view.setSize (1200, view.preferredHeight (1200));
    CHECK (view.layout() == ChordGuideView::Layout::large);
    CHECK (view.preferredHeight (1200) > regularHeight);
    CHECK (view.currentDiagram().getWidth() > 106);

    view.setSize (360, view.preferredHeight (360));
    CHECK (view.layout() == ChordGuideView::Layout::stacked);
}

TEST_CASE ("Chord guide without an analysis shows no diagrams", "[gui][chordguide]")
{
    ScopedLanguage english ("en");
    AppFixture f;
    ChordGuideView view (f.app());
    view.setSize (900, view.preferredHeight (900));
    view.refresh();
    CHECK_FALSE (view.currentDiagram().isVisible());
    CHECK_FALSE (view.nextDiagram().isVisible());
    CHECK (view.preferredHeight (900) > 20); // the "Practice" title
    CHECK (view.preferredHeight (900) < 80);
}
