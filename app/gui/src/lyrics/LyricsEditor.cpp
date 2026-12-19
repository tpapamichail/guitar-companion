#include "gc/gui/lyrics/LyricsEditor.h"
#include "gc/gui/Typography.h"

#include "gc/analysis/Lyrics.h"
#include "gc/analysis/Transcription.h"
#include "gc/gui/Theme.h"
#include "gc/library/TimeFormatting.h"

#include <algorithm>
#include <cmath>

namespace gc::gui
{
namespace
{
juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

/** Language names in their own language (no OS locale lookup in JUCE). */
juce::String languageName (const std::string& code)
{
    static const std::pair<const char*, const char*> names[] = {
        { "el", "Ελληνικά" }, { "en", "English" },   { "ar", "العربية" },  { "de", "Deutsch" }, { "es", "Español" },
        { "fr", "Français" }, { "it", "Italiano" },  { "ja", "日本語" },   { "ko", "한국어" },  { "nl", "Nederlands" },
        { "pl", "Polski" },   { "pt", "Português" }, { "vi", "Tiếng Việt" }, { "zh", "中文" },
    };
    if (code == "auto")
        return gc::tr ("Detect language");
    for (const auto& [key, name] : names)
        if (code == key)
            return juce::String::fromUTF8 (name);
    return utf8 (code);
}

constexpr int padding = 22, spacing = 12, rowHeight = 22, resultHeight = 28, resultSpacing = 3;
} // namespace

//==============================================================================
/** A small indeterminate progress indicator (ProgressView). */
class LyricsEditor::Spinner final : public juce::Component, private juce::Timer
{
public:
    Spinner() { setInterceptsMouseClicks (false, false); }
    void visibilityChanged() override
    {
        if (isVisible())
            startTimerHz (20);
        else
            stopTimer();
    }
    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (2);
        const auto size = std::min (area.getWidth(), area.getHeight());
        const auto box = area.withSizeKeepingCentre (size, size);
        juce::Path arc;
        arc.addCentredArc (box.getCentreX(), box.getCentreY(), size / 2, size / 2, angle, 0,
                           juce::MathConstants<float>::pi * 1.4f, true);
        g.setColour (Theme::colour (*this, secondaryTextColourId));
        g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    void timerCallback() override
    {
        angle += 0.35f;
        repaint();
    }
    float angle = 0;
};

/** The LRCLIB matches; a click puts a match into the draft. */
class LyricsEditor::ResultList final : public juce::Component
{
public:
    explicit ResultList (LyricsEditor& o) : owner (o)
    {
        viewport.setViewedComponent (&rows, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        rows.list = this;
    }

    int contentHeight() const
    {
        const auto n = (int) owner.matches.size();
        return std::max (0, n * resultHeight + (n - 1) * resultSpacing);
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        rows.setSize (viewport.getMaximumVisibleWidth(), contentHeight());
    }

    void update()
    {
        resized();
        rows.repaint();
    }

private:
    struct Rows final : juce::Component
    {
        ResultList* list = nullptr;

        void paint (juce::Graphics& g) override
        {
            auto& o = list->owner;
            const auto draft = o.draft();
            const auto text = Theme::colour (o, primaryTextColourId);
            const auto secondary = Theme::colour (o, secondaryTextColourId);
            const auto accent = Theme::colour (o, accentColourId);
            const auto ink = Theme::colour (o, inkColourId);
            for (std::size_t i = 0; i < o.matches.size(); ++i)
            {
                const auto& match = o.matches[i];
                auto row = juce::Rectangle<float> (0, (float) i * (resultHeight + resultSpacing), (float) getWidth(),
                                                   (float) resultHeight);
                const auto chosen = utf8 (match.text).trim() == draft;
                g.setColour (chosen ? accent.withAlpha (0.15f) : secondary.withMultipliedAlpha (0.06f));
                g.fillRoundedRectangle (row, 6.0f);
                row.reduce (6, 0);
                g.setFont (Typography::font (TextStyle::body));
                g.setColour (secondary);
                g.drawText (utf8 (TimeFormatting::clock (match.duration)), row.removeFromRight (44),
                            juce::Justification::centredRight, false);
                if (match.isSynced)
                {
                    g.setColour (ink);
                    g.drawText (gc::tr ("Synced"), row.removeFromRight (110), juce::Justification::centredRight, true);
                }
                const auto bold = Typography::font (TextStyle::body, FontWeight::semibold);
                const auto title = utf8 (match.title);
                const auto titleWidth = std::min (row.getWidth() * 0.6f, juce::GlyphArrangement::getStringWidth (bold, title) + 4);
                g.setColour (text);
                g.setFont (bold);
                g.drawText (title, row.removeFromLeft (titleWidth), juce::Justification::centredLeft, true);
                row.removeFromLeft (6);
                g.setColour (secondary);
                g.setFont (Typography::font (TextStyle::body));
                g.drawText (utf8 (match.artist), row, juce::Justification::centredLeft, true);
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! isEnabled())
                return;
            const auto index = e.getPosition().y / (resultHeight + resultSpacing);
            if (index >= 0)
                list->owner.chooseResult ((std::size_t) index);
        }
    };

    LyricsEditor& owner;
    juce::Viewport viewport;
    Rows rows;
};

//==============================================================================
LyricsEditor::LyricsEditor (app::AppController& c, Song s) : controller (c), song (std::move (s))
{
    setComponentID ("lyricsEditor");
    setWantsKeyboardFocus (true);
    resultList = std::make_unique<ResultList> (*this);
    searchSpinner = std::make_unique<Spinner>();
    transcribeSpinner = std::make_unique<Spinner>();

    heading.setFont (Typography::font (TextStyle::title2, FontWeight::semibold));
    duration.setFont (Typography::font (TextStyle::body)); // .monospacedDigit(): SF digits are tabular
    duration.setJustificationType (juce::Justification::centredRight);
    duration.setText (utf8 (TimeFormatting::clock (song.durationSeconds)), juce::dontSendNotification);
    for (auto* label : { &messageLabel, &hintLabel, &kindLabel, &transcriptionStatus })
        label->setFont (Typography::font (TextStyle::body));
    for (auto* label : { &privacyNote, &transcriptionNote }) // .font(.callout)
        label->setFont (Typography::font (TextStyle::callout));
    transcriptionTitle.setFont (Typography::font (TextStyle::title3, FontWeight::semibold));
    transcriptionTitle.setText (juce::String::fromUTF8 ("Cohere Transcribe 2 Nano"), juce::dontSendNotification);
    transcriptionNote.setJustificationType (juce::Justification::topLeft);
    for (auto* label : { &privacyNote, &messageLabel, &hintLabel, &kindLabel, &transcriptionNote, &transcriptionStatus })
        label->setMinimumHorizontalScale (1.0f); // wrap or elide, never squash
    for (auto* label : { &heading, &duration, &privacyNote, &messageLabel, &hintLabel, &kindLabel, &transcriptionTitle,
                         &transcriptionStatus, &transcriptionNote })
        addAndMakeVisible (*label);

    titleField.setText (utf8 (song.title), false);
    artistField.setText (utf8 (song.artist), false);
    for (auto* field : { &titleField, &artistField })
    {
        field->setFont (Typography::font (TextStyle::body));
        field->setIndents (5, 3);
        field->onTextChange = [this] { update(); };
        field->onReturnKey = [this] { search(); };
        addAndMakeVisible (*field);
    }
    titleField.setComponentID ("title");
    artistField.setComponentID ("artist");

    editor.setComponentID ("lyrics");
    editor.setMultiLine (true, true);
    editor.setReturnKeyStartsNewLine (true);
    editor.setScrollbarsShown (true);
    editor.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain))
                        .withPointHeight (13.0f)); // .font(.body.monospaced())
    editor.setIndents (8, 6);
    editor.setText (utf8 (song.lyrics.value_or (std::string())), false);
    editor.onTextChange = [this] { update(); };
    addAndMakeVisible (editor);

    searchButton.onClick = [this] { search(); };
    transcribeButton.onClick = [this] { transcribe(); };
    stopButton.onClick = [this] { stopTranscription(); };
    importButton.onClick = [this] { chooseImportFile(); };
    cancelButton.onClick = [this] { cancel(); };
    saveButton.onClick = [this] { save(); };
    saveButton.setComponentID ("lyrics.save");
    cancelButton.setComponentID ("lyrics.cancel");
    for (auto* button : { &searchButton, &transcribeButton, &stopButton, &importButton, &cancelButton, &saveButton })
        addAndMakeVisible (*button);

    languageBox.onChange = [this] {
        const auto& codes = transcriptionLanguages();
        const auto index = languageBox.getSelectedItemIndex();
        if (index >= 0 && index < (int) codes.size())
            languageCode = utf8 (codes[(std::size_t) index]);
    };
    addAndMakeVisible (languageBox);
    addAndMakeVisible (*resultList);
    addChildComponent (*searchSpinner);
    addChildComponent (*transcribeSpinner);

    relabel();
    lookAndFeelChanged();
    controller.addListener (this);
    gc::Localization::shared().addListener (this);
    setSize (defaultWidth, defaultHeight);
    update();
}

LyricsEditor::~LyricsEditor()
{
    if (transcriptionToken)
        transcriptionToken->cancel();
    gc::Localization::shared().removeListener (this);
    controller.removeListener (this);
}

// MARK: State

juce::String LyricsEditor::draft() const { return editor.getText().trim(); }

void LyricsEditor::setDraft (const juce::String& text)
{
    editor.setText (text, false);
    update();
}

void LyricsEditor::setSearchTitle (const juce::String& title)
{
    titleField.setText (title, false);
    update();
}

void LyricsEditor::setSearchArtist (const juce::String& artist)
{
    artistField.setText (artist, false);
    update();
}

void LyricsEditor::setLanguage (const juce::String& code)
{
    const auto& codes = transcriptionLanguages();
    for (std::size_t i = 0; i < codes.size(); ++i)
        if (utf8 (codes[i]) == code)
        {
            languageCode = code;
            languageBox.setSelectedItemIndex ((int) i, juce::dontSendNotification);
        }
}

// MARK: Rules

bool LyricsEditor::canSearch() const { return titleField.getText().trim().isNotEmpty() && ! searching && ! transcribing; }

bool LyricsEditor::canTranscribe() const
{
    const auto& status = controller.workerStatus();
    return draft().isEmpty() && song.stems.contains (StemKind::vocals) && status.state == app::WorkerStatus::State::ready
           && status.info.supportsTranscription;
}

bool LyricsEditor::canStartTranscription() const
{
    return canTranscribe() && ! transcribing && ! searching && ! controller.job().has_value();
}

bool LyricsEditor::canSave() const
{
    if (transcribing)
        return false;
    const auto text = draft();
    if (text.isEmpty())
        return song.lyrics.has_value();
    return ! Lyrics (text.toStdString()).lines().empty();
}

juce::String LyricsEditor::saveTitle() const
{
    return draft().isEmpty() && song.lyrics.has_value() ? gc::tr ("Remove Lyrics") : gc::tr ("Save");
}

juce::String LyricsEditor::draftKind() const
{
    const auto text = draft();
    if (text.isEmpty())
        return {};
    return Lyrics (text.toStdString()).isSynced() ? gc::tr ("Synced") : gc::tr ("Plain text");
}

// MARK: Actions

void LyricsEditor::search()
{
    if (! canSearch())
        return;
    searching = true;
    note.reset();
    matches.clear();
    const auto generation = ++searchGeneration;
    update();
    juce::Component::SafePointer<LyricsEditor> safe (this);
    controller.searchLyrics (titleField.getText().trim().toStdString(), artistField.getText().toStdString(),
                             song.durationSeconds,
                             [safe, generation] (std::vector<LyricsSearch::Match> found, std::exception_ptr error) {
                                 auto* self = safe.getComponent();
                                 if (self == nullptr || generation != self->searchGeneration)
                                     return;
                                 self->searching = false;
                                 if (error)
                                 {
                                     try
                                     {
                                         std::rethrow_exception (error);
                                     }
                                     catch (const LyricsSearchError& e)
                                     {
                                         self->note = e.kind() == LyricsSearchError::Kind::throttled
                                                          ? gc::tr ("Please wait before searching again.")
                                                          : gc::tr ("Could not reach LRCLIB. Try again later.");
                                     }
                                     catch (...)
                                     {
                                         self->note = gc::tr ("Could not reach LRCLIB. Try again later.");
                                     }
                                 }
                                 else
                                 {
                                     self->matches = std::move (found);
                                     if (self->matches.empty())
                                         self->note = self->canTranscribe()
                                                          ? gc::tr ("No lyrics found. Try transcribing the vocals below.")
                                                          : gc::tr ("No lyrics found. Try a different title or artist.");
                                 }
                                 self->update();
                             });
}

void LyricsEditor::chooseResult (std::size_t index)
{
    if (index >= matches.size() || transcribing)
        return;
    setDraft (utf8 (matches[index].text));
    note.reset();
    update();
}

void LyricsEditor::transcribe()
{
    if (! canStartTranscription())
        return;
    note.reset();
    transcribing = true;
    transcriptionToken = process::CancelToken();
    const auto generation = ++transcriptionGeneration;
    update();
    juce::Component::SafePointer<LyricsEditor> safe (this);
    controller.transcribeVocals (
        song, languageCode.toStdString(),
        [safe, generation] (std::optional<std::string> text, std::exception_ptr error) {
            auto* self = safe.getComponent();
            if (self == nullptr || generation != self->transcriptionGeneration || ! self->transcribing)
                return;
            self->transcribing = false;
            self->transcriptionToken.reset();
            if (text)
            {
                if (self->draft().isEmpty())
                {
                    self->editor.setText (utf8 (*text), false);
                    self->matches.clear();
                    self->note = gc::tr ("Draft from vocals. Check the words and timing before saving.");
                }
            }
            else if (error)
            {
                try
                {
                    std::rethrow_exception (error);
                }
                catch (const TranscriptionError& e)
                {
                    self->note = e.kind() == TranscriptionError::Kind::noWords
                                     ? gc::tr ("No timed words detected. Choose the song language and try again.")
                                     : gc::tr ("Transcription is unavailable. Update the worker and try again.");
                }
                catch (const worker::WorkerClientError& e)
                {
                    if (e.kind() == worker::WorkerClientError::Kind::worker && e.code() == "busy")
                        self->note = gc::tr ("The worker is busy. Try again shortly.");
                    else if (e.kind() != worker::WorkerClientError::Kind::cancelled)
                        self->note = gc::tr ("Transcription failed. Check the vocals and the model download.");
                }
                catch (...)
                {
                    self->note = gc::tr ("Transcription failed. Check the vocals and the model download.");
                }
            }
            self->update();
        },
        *transcriptionToken);
}

void LyricsEditor::stopTranscription()
{
    if (transcriptionToken)
        transcriptionToken->cancel();
    transcriptionToken.reset();
    transcribing = false;
    ++transcriptionGeneration;
    update();
}

void LyricsEditor::importFile (const juce::File& file)
{
    try
    {
        setDraft (utf8 (Lyrics::read (file)));
        note.reset();
    }
    catch (const std::exception&)
    {
        note = gc::tr ("Choose a nonempty UTF-8 lyrics file up to 1 MB.");
    }
    update();
}

void LyricsEditor::chooseImportFile()
{
    chooser = std::make_unique<juce::FileChooser> (gc::tr ("Import LRC or TXT…"), juce::File(), "*.lrc;*.txt");
    juce::Component::SafePointer<LyricsEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc) {
                              if (auto* self = safe.getComponent(); self != nullptr && fc.getResult() != juce::File())
                                  self->importFile (fc.getResult());
                          });
}

void LyricsEditor::save()
{
    if (! canSave())
        return;
    auto current = controller.song (song.id);
    if (! current)
        return;
    const auto text = draft();
    current->lyrics = text.isEmpty() ? std::nullopt : std::optional<std::string> (text.toStdString());
    controller.save (*current);
    close();
}

void LyricsEditor::cancel() { close(); }

void LyricsEditor::close()
{
    if (transcriptionToken)
        transcriptionToken->cancel();
    transcriptionToken.reset();
    transcribing = false;
    if (onClose)
        onClose();
    else
        controller.setEditingLyrics (false);
}

bool LyricsEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        cancel();
        return true;
    }
    return false;
}

// MARK: View

void LyricsEditor::appControllerChanged() { update(); }

void LyricsEditor::languageChanged()
{
    relabel();
    update();
}

void LyricsEditor::relabel()
{
    heading.setText (gc::tr ("Lyrics"), juce::dontSendNotification);
    titleField.setTextToShowWhenEmpty (gc::tr ("Title"), Theme::colour (*this, secondaryTextColourId));
    artistField.setTextToShowWhenEmpty (gc::tr ("Artist"), Theme::colour (*this, secondaryTextColourId));
    titleField.setTitle (gc::tr ("Title")); // Swift TextField labels
    artistField.setTitle (gc::tr ("Artist"));
    searchButton.setButtonText (gc::tr ("Search LRCLIB"));
    privacyNote.setText (gc::tr ("Search sends the title and artist to LRCLIB. Audio stays on this computer."),
                         juce::dontSendNotification);
    transcriptionStatus.setText (gc::tr ("Preparing model and transcribing…"), juce::dontSendNotification);
    transcriptionNote.setText (gc::tr ("Runs on this computer. First use downloads about 570 MB. Check the lyrics before saving."),
                               juce::dontSendNotification);
    stopButton.setButtonText (gc::tr ("Stop"));
    transcribeButton.setButtonText (gc::tr ("Transcribe Vocals"));
    hintLabel.setText (gc::tr ("Paste plain text or start each line with a time like [01:23.45]."), juce::dontSendNotification);
    importButton.setButtonText (gc::tr ("Import LRC or TXT…"));
    cancelButton.setButtonText (gc::tr ("Cancel"));
    editor.setTitle (gc::tr ("Lyrics"));

    languageBox.clear (juce::dontSendNotification);
    const auto& codes = transcriptionLanguages();
    for (std::size_t i = 0; i < codes.size(); ++i)
    {
        languageBox.addItem (languageName (codes[i]), (int) i + 1);
        if (utf8 (codes[i]) == languageCode)
            languageBox.setSelectedItemIndex ((int) i, juce::dontSendNotification);
    }
}

void LyricsEditor::update()
{
    const auto busy = searching || transcribing;
    titleField.setEnabled (! busy);
    artistField.setEnabled (! busy);
    searchButton.setEnabled (canSearch());
    searchSpinner->setVisible (searching);
    messageLabel.setText (note.value_or (juce::String()), juce::dontSendNotification);
    messageLabel.setVisible (note.has_value());
    resultList->setVisible (! matches.empty());
    resultList->setEnabled (! transcribing);
    resultList->update();

    const auto offerTranscription = canTranscribe() || transcribing;
    for (juce::Component* part : { (juce::Component*) &transcriptionTitle, (juce::Component*) &transcriptionNote })
        part->setVisible (offerTranscription);
    transcriptionStatus.setVisible (offerTranscription && transcribing);
    transcribeSpinner->setVisible (offerTranscription && transcribing);
    stopButton.setVisible (offerTranscription && transcribing);
    languageBox.setVisible (offerTranscription && ! transcribing);
    transcribeButton.setVisible (offerTranscription && ! transcribing);
    transcribeButton.setEnabled (! searching && ! controller.job().has_value());

    hintLabel.setEnabled (! transcribing);
    importButton.setEnabled (! transcribing);
    editor.setReadOnly (transcribing);
    editor.setEnabled (! transcribing);

    kindLabel.setText (draftKind(), juce::dontSendNotification);
    colourKindLabel();
    saveButton.setButtonText (saveTitle());
    saveButton.setEnabled (canSave());
    resized();
    repaint();
}

void LyricsEditor::colourKindLabel()
{
    const auto synced = kindLabel.getText() == gc::tr ("Synced");
    kindLabel.setColour (juce::Label::textColourId, Theme::colour (*this, synced ? inkColourId : secondaryTextColourId));
}

void LyricsEditor::lookAndFeelChanged()
{
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    for (auto* label : { &duration, &privacyNote, &messageLabel, &hintLabel, &transcriptionNote, &transcriptionStatus })
        label->setColour (juce::Label::textColourId, secondary);
    for (auto* label : { &heading, &transcriptionTitle })
        label->setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
    titleField.setTextToShowWhenEmpty (gc::tr ("Title"), secondary);
    artistField.setTextToShowWhenEmpty (gc::tr ("Artist"), secondary);
    for (auto* field : { &titleField, &artistField, &editor })
    {
        field->setColour (juce::TextEditor::backgroundColourId, Theme::colour (*this, controlBackgroundColourId));
        field->setColour (juce::TextEditor::textColourId, Theme::colour (*this, primaryTextColourId));
        field->setColour (juce::TextEditor::outlineColourId, Theme::colour (*this, separatorColourId));
        field->setColour (juce::TextEditor::focusedOutlineColourId, Theme::colour (*this, accentColourId));
        field->applyColourToAllText (Theme::colour (*this, primaryTextColourId)); // existing text keeps its colour otherwise
    }
    colourKindLabel();
}

void LyricsEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));
    if (transcriptionTitle.isVisible())
    {
        g.setColour (Theme::colour (*this, accentColourId).withAlpha (0.09f));
        g.fillRoundedRectangle (transcriptionBox.toFloat(), 8.0f);
        // Waveform glyph before the model name.
        g.setColour (Theme::colour (*this, primaryTextColourId));
        const auto glyph = transcriptionTitle.getBounds().withWidth (16).withX (transcriptionTitle.getX() - 20).toFloat();
        const float heights[] = { 0.3f, 0.7f, 1.0f, 0.6f, 0.35f };
        for (int i = 0; i < 5; ++i)
        {
            const auto h = glyph.getHeight() * 0.7f * heights[i];
            g.fillRoundedRectangle (glyph.getX() + (float) i * 3.4f, glyph.getCentreY() - h / 2, 1.8f, h, 0.9f);
        }
    }
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (divider);
}

void LyricsEditor::resized()
{
    auto area = getLocalBounds().reduced (padding);
    const auto textWidth = [] (const juce::Font& font, const juce::String& text) {
        return juce::GlyphArrangement::getStringWidthInt (font, text);
    };
    const auto buttonWidth = [&] (const juce::TextButton& b) { return textWidth (Typography::font (TextStyle::body), b.getButtonText()) + 28; };

    auto row = area.removeFromTop (28);
    duration.setBounds (row.removeFromRight (80));
    heading.setBounds (row);
    area.removeFromTop (spacing);

    row = area.removeFromTop (rowHeight);
    searchButton.setBounds (row.removeFromRight (buttonWidth (searchButton)));
    if (searching)
    {
        row.removeFromRight (6);
        searchSpinner->setBounds (row.removeFromRight (20));
    }
    row.removeFromRight (8);
    const auto fieldWidth = (row.getWidth() - 8) / 2;
    titleField.setBounds (row.removeFromLeft (fieldWidth));
    row.removeFromLeft (8);
    artistField.setBounds (row);
    area.removeFromTop (spacing / 2);
    privacyNote.setBounds (area.removeFromTop (18));

    if (messageLabel.isVisible())
    {
        area.removeFromTop (spacing / 2);
        messageLabel.setBounds (area.removeFromTop (18));
    }
    if (resultList->isVisible())
    {
        area.removeFromTop (spacing);
        resultList->setBounds (area.removeFromTop (std::min (96, resultList->contentHeight())));
    }
    if (transcriptionTitle.isVisible())
    {
        area.removeFromTop (spacing);
        // The note wraps (two lines in Greek): size the box to it.
        juce::AttributedString noteText;
        noteText.append (transcriptionNote.getText(), Typography::font (TextStyle::callout));
        juce::TextLayout noteLayout;
        noteLayout.createLayout (noteText, (float) (area.getWidth() - 20 - 40));
        const auto noteHeight = (int) std::ceil (noteLayout.getHeight()) + 4;
        transcriptionBox = area.removeFromTop (10 + rowHeight + 5 + noteHeight + 10);
        auto box = transcriptionBox.reduced (10);
        auto top = box.removeFromTop (rowHeight);
        if (transcribing)
        {
            stopButton.setBounds (top.removeFromRight (buttonWidth (stopButton)));
            top.removeFromRight (8);
            const auto statusWidth = textWidth (Typography::font (TextStyle::body), transcriptionStatus.getText()) + 12;
            transcriptionStatus.setBounds (top.removeFromRight (statusWidth));
            transcribeSpinner->setBounds (top.removeFromRight (20));
        }
        else
        {
            transcribeButton.setBounds (top.removeFromRight (buttonWidth (transcribeButton)));
            top.removeFromRight (8);
            languageBox.setBounds (top.removeFromRight (148));
        }
        top.removeFromLeft (22); // glyph
        transcriptionTitle.setBounds (top);
        box.removeFromTop (5);
        transcriptionNote.setBounds (box);
    }
    else
    {
        transcriptionBox = {};
    }

    area.removeFromTop (spacing);
    divider = area.removeFromTop (1);
    area.removeFromTop (spacing);
    row = area.removeFromTop (rowHeight);
    importButton.setBounds (row.removeFromRight (buttonWidth (importButton)));
    hintLabel.setBounds (row);
    area.removeFromTop (spacing);

    auto bottom = area.removeFromBottom (rowHeight);
    saveButton.setBounds (bottom.removeFromRight (std::max (80, buttonWidth (saveButton))));
    bottom.removeFromRight (8);
    cancelButton.setBounds (bottom.removeFromRight (std::max (80, buttonWidth (cancelButton))));
    kindLabel.setBounds (bottom);
    area.removeFromBottom (spacing);
    editor.setBounds (area);
}

//==============================================================================
LyricsEditorWindow::LyricsEditorWindow (app::AppController& controller, const Song& song)
    : DialogWindow (gc::tr ("Lyrics"),
                    juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId), true,
                    true)
{
    setUsingNativeTitleBar (true);
    setBackgroundColour (Theme::colour (*this, windowBackgroundColourId));
    setContentOwned (new LyricsEditor (controller, song), true);
    setResizable (false, false);
}

void LyricsEditorWindow::closeButtonPressed() { editor().cancel(); }
} // namespace gc::gui
