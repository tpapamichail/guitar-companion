#pragma once

#include "gc/app/AppController.h"
#include "gc/import/LyricsSearch.h"
#include "gc/process/CancelToken.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace gc::gui
{
/** Add or edit a song's lyrics (Views/LyricsEditor.swift): LRCLIB search by
    title and artist, transcription of the vocals stem (when the draft is empty,
    the song has vocals and the worker reports the capability), LRC/TXT import
    and a plain text editor. Saving writes `Song::lyrics` through the controller
    (an empty draft removes them). */
class LyricsEditor final : public juce::Component,
                           private app::AppController::Listener,
                           private gc::Localization::Listener
{
public:
    static constexpr int defaultWidth = 660;
    static constexpr int defaultHeight = 590;

    LyricsEditor (app::AppController& controller, Song song);
    ~LyricsEditor() override;

    /** Called after Save or Cancel. Default: `controller.setEditingLyrics (false)`. */
    std::function<void()> onClose;

    // State (trimmed like the Swift view)
    juce::String draft() const;
    void setDraft (const juce::String& text);
    void setSearchTitle (const juce::String& title);
    void setSearchArtist (const juce::String& artist);
    void setLanguage (const juce::String& code);
    const juce::String& language() const { return languageCode; }
    bool isSearching() const { return searching; }
    bool isTranscribing() const { return transcribing; }
    const std::vector<LyricsSearch::Match>& results() const { return matches; }
    const std::optional<juce::String>& message() const { return note; }

    // Rules
    bool canSearch() const;
    /** Empty draft, a vocals stem and a worker that can transcribe. */
    bool canTranscribe() const;
    bool canStartTranscription() const;
    bool canSave() const;
    /** "Remove Lyrics" for an empty draft of a song with lyrics, otherwise "Save". */
    juce::String saveTitle() const;
    /** "Synced" / "Plain text" / nothing for an empty draft. */
    juce::String draftKind() const;

    // Actions
    void search();
    void chooseResult (std::size_t index);
    void transcribe();
    void stopTranscription();
    /** Reads an LRC/TXT file into the draft (the file is not changed). */
    void importFile (const juce::File& file);
    /** Shows a file chooser, then `importFile`. */
    void chooseImportFile();
    void save();
    void cancel();

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class ResultList;
    class Spinner;

    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void update();
    void close();
    void colourKindLabel();

    app::AppController& controller;
    Song song;
    juce::String languageCode { "auto" };
    bool searching = false, transcribing = false;
    std::vector<LyricsSearch::Match> matches;
    std::optional<juce::String> note;
    std::uint64_t searchGeneration = 0, transcriptionGeneration = 0;
    std::optional<process::CancelToken> transcriptionToken;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Label heading, duration, privacyNote, messageLabel, transcriptionTitle, transcriptionStatus, transcriptionNote,
        hintLabel, kindLabel;
    juce::TextEditor titleField, artistField, editor;
    juce::TextButton searchButton, transcribeButton, stopButton, importButton, cancelButton, saveButton;
    juce::ComboBox languageBox;
    std::unique_ptr<ResultList> resultList;
    std::unique_ptr<Spinner> searchSpinner, transcribeSpinner;
    juce::Rectangle<int> transcriptionBox, divider;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricsEditor)
};

/** The lyrics editor as a sheet-like dialog window. */
class LyricsEditorWindow final : public juce::DialogWindow
{
public:
    LyricsEditorWindow (app::AppController& controller, const Song& song);
    void closeButtonPressed() override;
    LyricsEditor& editor() { return *static_cast<LyricsEditor*> (getContentComponent()); }
};
} // namespace gc::gui
