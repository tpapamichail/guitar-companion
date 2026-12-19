// LyricsEditor flows: LRCLIB search, transcription, import, save/remove
// (Views/LyricsEditor.swift).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "gc/gui/Theme.h"
#include "gc/gui/lyrics/LyricsEditor.h"
#include "gui/lyrics/PracticeFixture.h"

using namespace gc;
using namespace gc::gui;
using namespace gc::test;

namespace
{
const char* lrclibBody = R"json([{"id":7,"trackName":"Funk Practice","artistName":"Test Band","duration":24,"plainLyrics":"la la","syncedLyrics":"[00:01.00]la la","instrumental":false},
{"id":8,"trackName":"Funk Practice (Live)","artistName":"Test Band","duration":250,"plainLyrics":"live words","syncedLyrics":null,"instrumental":false}])json";

auto transport (std::string body, int* requests = nullptr)
{
    return [body, requests] (const LyricsRequest&) {
        if (requests != nullptr)
            ++*requests;
        return LyricsResponse { 200, {}, body };
    };
}

Song current (PracticeFixture& f) { return *f.app().song (f.song.id); }
} // namespace

TEST_CASE ("Lyrics editor starts from the song and saves the edited lyrics", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    int closed = 0;
    LyricsEditor editor (f.app(), current (f));
    editor.onClose = [&] { ++closed; };
    editor.setSize (LyricsEditor::defaultWidth, LyricsEditor::defaultHeight);
    CHECK (editor.draft() == juce::String (fixtureLyrics()).trim());
    CHECK (editor.draftKind() == "Synced");
    CHECK (editor.saveTitle() == "Save");
    CHECK (editor.canSave());
    CHECK_FALSE (editor.canTranscribe()); // the draft is not empty

    editor.setDraft ("  Just words\nMore words  ");
    CHECK (editor.draftKind() == "Plain text");
    editor.save();
    CHECK (closed == 1);
    CHECK (f.stored (f.song.id).lyrics == std::optional<std::string> ("Just words\nMore words"));
}

TEST_CASE ("An empty draft removes the lyrics, or cannot be saved without lyrics", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    {
        LyricsEditor editor (f.app(), current (f));
        editor.onClose = [] {};
        editor.setDraft ("   ");
        CHECK (editor.draftKind().isEmpty());
        CHECK (editor.saveTitle() == "Remove Lyrics");
        CHECK (editor.canSave());
        editor.save();
        CHECK_FALSE (f.stored (f.song.id).lyrics.has_value());
    }
    LyricsEditor editor (f.app(), current (f));
    CHECK (editor.saveTitle() == "Save");
    CHECK_FALSE (editor.canSave());
}

TEST_CASE ("Cancel and Escape close without saving; the default close ends editing", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    f.app().setEditingLyrics (true);
    LyricsEditor editor (f.app(), current (f));
    editor.setDraft ("changed");
    CHECK (editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (f.app().editingLyrics());
    CHECK (f.stored (f.song.id).lyrics == std::optional<std::string> (fixtureLyrics()));
}

TEST_CASE ("LRCLIB search lists matches and a match fills the draft", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    int requests = 0;
    AppFixture g ([&] (app::AppController::Options& o) { o.lyricsTransport = transport (lrclibBody, &requests); });
    auto song = g.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Funk Practice", 6);
    song.artist = "Test Band";
    g.app().save (song);

    LyricsEditor editor (g.app(), *g.app().song (song.id));
    CHECK (editor.canSearch());
    editor.setSearchTitle ("   ");
    CHECK_FALSE (editor.canSearch());
    editor.setSearchTitle ("Funk Practice");

    editor.search();
    CHECK (editor.isSearching());
    CHECK_FALSE (editor.canSearch());
    g.executor.drain();
    CHECK_FALSE (editor.isSearching());
    CHECK (requests == 1);
    REQUIRE (editor.results().size() == 2);
    CHECK_FALSE (editor.message().has_value());

    editor.chooseResult (0);
    CHECK (editor.draft() == "[00:01.00]la la");
    CHECK (editor.draftKind() == "Synced");
}

TEST_CASE ("LRCLIB search reports no matches and failures", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    bool fail = false, throttle = false;
    AppFixture f ([&] (app::AppController::Options& o) {
        o.lyricsTransport = [&] (const LyricsRequest&) -> LyricsResponse {
            if (fail)
                throw std::runtime_error ("offline");
            if (throttle)
                return { 429, { { "Retry-After", "30" } }, "" };
            return { 200, {}, "[]" };
        };
    });
    auto withVocals = f.addSeparatedSong ({ StemKind::vocals, StemKind::instrumental }, "Song", 6);
    {
        LyricsEditor editor (f.app(), withVocals);
        REQUIRE (editor.canTranscribe());
        editor.search();
        f.executor.drain();
        REQUIRE (editor.message().has_value());
        CHECK (*editor.message() == "No lyrics found. Try transcribing the vocals below.");
    }
    auto plain = f.addSong ("Plain");
    {
        LyricsEditor editor (f.app(), plain);
        CHECK_FALSE (editor.canTranscribe());
        juce::Thread::sleep (320);
        editor.search();
        f.executor.drain();
        CHECK (*editor.message() == "No lyrics found. Try a different title or artist.");

        fail = true;
        juce::Thread::sleep (320); // LRCLIB requests are spaced 300 ms apart
        editor.search();
        f.executor.drain();
        CHECK (*editor.message() == "Could not reach LRCLIB. Try again later.");

        fail = false;
        throttle = true;
        juce::Thread::sleep (320);
        editor.search();
        f.executor.drain();
        CHECK (*editor.message() == "Please wait before searching again.");
    }
}

TEST_CASE ("Transcription fills an empty draft with the vocals' words", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (false);
    f.worker->words = { { "Hello", 1.0, 1.5 }, { "world", 1.6, 2.0 } };
    LyricsEditor editor (f.app(), current (f));
    REQUIRE (editor.canTranscribe());
    CHECK (editor.canStartTranscription());
    editor.setLanguage ("en");
    editor.transcribe();
    CHECK (editor.isTranscribing());
    CHECK_FALSE (editor.canSearch());
    CHECK_FALSE (editor.canSave());
    f.executor.drain();
    CHECK_FALSE (editor.isTranscribing());
    CHECK (editor.draft().contains ("Hello world"));
    CHECK (*editor.message() == "Draft from vocals. Check the words and timing before saving.");
    REQUIRE (f.worker->transcriptions.size() == 1);
    CHECK (f.worker->transcriptions[0].second == "en");
}

TEST_CASE ("Transcription errors become messages and Stop drops the result", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (false);
    LyricsEditor editor (f.app(), current (f));

    f.worker->words = {};
    editor.transcribe();
    f.executor.drain();
    CHECK (*editor.message() == "No timed words detected. Choose the song language and try again.");

    f.worker->transcribeError = worker::WorkerClientError::worker ("busy", "busy");
    editor.transcribe();
    f.executor.drain();
    CHECK (*editor.message() == "The worker is busy. Try again shortly.");

    f.worker->transcribeError = worker::WorkerClientError::worker ("transcription_failed", "boom");
    editor.transcribe();
    f.executor.drain();
    CHECK (*editor.message() == "Transcription failed. Check the vocals and the model download.");

    f.worker->transcribeError.reset();
    f.worker->words = { { "Late", 1.0, 1.5 } };
    editor.transcribe();
    editor.stopTranscription();
    CHECK_FALSE (editor.isTranscribing());
    f.executor.drain();
    CHECK (editor.draft().isEmpty());
}

TEST_CASE ("Transcription is offered only when the worker reports the capability", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    AppFixture f ({}, false); // no worker
    const auto song = f.addSeparatedSong();
    LyricsEditor editor (f.app(), song);
    CHECK_FALSE (editor.canTranscribe());
}

TEST_CASE ("Importing an LRC file fills the draft; a bad file explains the limits", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f (false);
    LyricsEditor editor (f.app(), current (f));
    const auto file = f.root.child ("song.lrc");
    REQUIRE (file.replaceWithText ("[00:02.00]Imported line\n"));
    const auto before = file.loadFileAsString();
    editor.importFile (file);
    CHECK (editor.draft() == "[00:02.00]Imported line");
    CHECK_FALSE (editor.message().has_value());
    CHECK (file.loadFileAsString() == before); // unchanged

    const auto empty = f.root.child ("empty.txt");
    REQUIRE (empty.replaceWithText (""));
    editor.importFile (empty);
    CHECK (*editor.message() == "Choose a nonempty UTF-8 lyrics file up to 1 MB.");
}

TEST_CASE ("The lyrics sheet uses the macOS control sizes and text styles of LyricsEditor.swift", "[gui][lyrics]")
{
    ScopedLanguage english ("en");
    PracticeFixture f;
    LyricsEditor editor (f.app(), current (f));
    editor.setSize (LyricsEditor::defaultWidth, LyricsEditor::defaultHeight);
    auto* title = dynamic_cast<juce::TextEditor*> (editor.findChildWithID ("title"));
    auto* lyrics = dynamic_cast<juce::TextEditor*> (editor.findChildWithID ("lyrics"));
    auto* save = dynamic_cast<juce::Button*> (editor.findChildWithID ("lyrics.save"));
    auto* cancel = dynamic_cast<juce::Button*> (editor.findChildWithID ("lyrics.cancel"));
    REQUIRE (title != nullptr);
    REQUIRE (lyrics != nullptr);
    REQUIRE (save != nullptr);
    REQUIRE (cancel != nullptr);
    CHECK (title->getHeight() == 22); // regular TextField
    CHECK (save->getHeight() == 22);  // regular push buttons
    CHECK (cancel->getHeight() == 22);
    // A plain Save button (no .borderedProminent).
    CHECK (save->getProperties()[Theme::styleProperty].toString().isEmpty());
    // .font(.body.monospaced()): 13 pt.
    CHECK (lyrics->getFont().getHeightInPoints() == Catch::Approx (13.0f).margin (0.5f));
}
