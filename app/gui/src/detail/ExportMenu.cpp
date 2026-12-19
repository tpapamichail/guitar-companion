#include "gc/gui/DisplayNames.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/detail/DetailViews.h"

namespace gc::gui
{
namespace
{
    constexpr ExportFormat formats[] = { ExportFormat::wav, ExportFormat::flac, ExportFormat::mp3 };
    constexpr int ffmpegNoteID = 99;
} // namespace

ExportMenu::ExportMenu (app::AppController& controller, Dialogs& dialogsToUse, Uuid songID)
    : app (controller), dialogs (dialogsToUse), song (songID)
{
    setName ("ExportMenu");
    // A bordered pull-down: "square.and.arrow.up", the label and the tinted badge.
    exportButton.setBordered (true);
    exportButton.setFont (Typography::font (TextStyle::body));
    exportButton.setGlyphSize (15.0f);
    exportButton.setMenuIndicator (practice::IconButton::MenuIndicator::badge);
    exportButton.onClick = [this] {
        menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton),
                              [safe = juce::Component::SafePointer<ExportMenu> (this)] (int result) {
                                  if (safe != nullptr && result != 0)
                                      safe->perform (result);
                              });
    };
    addAndMakeVisible (exportButton);
    languageChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    appControllerChanged();
    setSize (exportButton.idealWidth(), 24);
}

ExportMenu::~ExportMenu()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

void ExportMenu::languageChanged()
{
    exportButton.setText (gc::tr ("Export"));
    setSize (exportButton.idealWidth(), getHeight());
}

void ExportMenu::appControllerChanged()
{
    exportButton.setEnabled (! app.exportInProgress());
    exportButton.setTooltip (app.exportInProgress() ? gc::tr ("Export") + juce::String::fromUTF8 ("…") : juce::String());
}

juce::PopupMenu ExportMenu::menu() const
{
    juce::PopupMenu menu;
    const auto current = app.song (song);
    if (! current)
        return menu;
    const auto& practice = app.practice();
    const auto percent = static_cast<int> (std::lround (practice.rate * 100.0f));
    const auto semitones = static_cast<int> (practice.pitchSemitones);
    const auto neutral = practice.rate == 1.0f && practice.pitchSemitones == 0.0f;
    menu.addItem (ExportItems::practiceToggle,
                  gc::tr ("At Practice Speed and Pitch ({1}%, {2})", juce::String (percent),
                          (semitones >= 0 ? "+" : "") + juce::String (semitones)),
                  app.loadedSongID() == song && ! neutral, app.exportWithPracticeSettings);
    menu.addSeparator();

    const auto mp3 = app.mp3Available();
    for (int f = 0; f < 3; ++f)
    {
        const auto format = formats[f];
        juce::PopupMenu sub;
        sub.addItem (ExportItems::id (f, ExportItems::vocalsOnly), gc::tr ("Vocals Only"),
                     current->stems.count (StemKind::vocals) > 0);
        sub.addItem (ExportItems::id (f, ExportItems::withoutVocals), gc::tr ("Backing Track (No Vocals)"));
        sub.addItem (ExportItems::id (f, ExportItems::currentMix), gc::tr ("Current Mix"));
        sub.addSeparator();
        juce::PopupMenu stems;
        for (const auto& [kind, file] : current->stems)
        {
            const auto index = static_cast<int> (std::find (allStemKinds.begin(), allStemKinds.end(), kind) - allStemKinds.begin());
            stems.addItem (ExportItems::id (f, ExportItems::stemBase + index), displayName (kind));
        }
        sub.addSubMenu (gc::tr ("Single Stem"), stems);
        sub.addItem (ExportItems::id (f, ExportItems::allStems), gc::tr ("All Stems to a Folder…"));
        menu.addSubMenu (juce::String (std::string (fileExtension (format))).toUpperCase(), sub,
                         ! (needsExternalEncoder (format) && ! mp3));
    }
    if (! mp3)
        menu.addItem (ffmpegNoteID, gc::tr ("MP3 export needs FFmpeg (brew install ffmpeg)"), false);
    return menu;
}

void ExportMenu::perform (int result)
{
    if (result == ExportItems::practiceToggle)
    {
        app.exportWithPracticeSettings = ! app.exportWithPracticeSettings;
        return;
    }
    const auto f = result / 100 - 1, item = result % 100;
    const auto current = app.song (song);
    if (! current || f < 0 || f > 2)
        return;
    const auto format = formats[f];
    if (item == ExportItems::allStems)
    {
        dialogs.chooseFolder (gc::tr ("Export Here"), [this, safe = juce::Component::SafePointer<ExportMenu> (this), format] (const juce::File& parent) {
            if (safe == nullptr)
                return;
            if (const auto s = app.song (song))
                app.exportAllStems (*s, format, parent);
        });
        return;
    }
    ExportSelection selection;
    switch (item)
    {
        case ExportItems::vocalsOnly: selection = ExportSelection::vocalsOnly(); break;
        case ExportItems::withoutVocals: selection = ExportSelection::withoutVocals(); break;
        case ExportItems::currentMix: selection = ExportSelection::currentMix(); break;
        default:
        {
            const auto index = item - ExportItems::stemBase;
            if (index < 0 || index >= static_cast<int> (allStemKinds.size()))
                return;
            selection = ExportSelection::stem (allStemKinds[static_cast<size_t> (index)]);
        }
    }
    const auto speed = app.exportWithPracticeSettings ? app.practice().rate : 1.0f;
    dialogs.chooseSaveFile (juce::String::fromUTF8 (selection.fileName (current->title, format, speed).c_str()),
                            [this, safe = juce::Component::SafePointer<ExportMenu> (this), selection, format] (const juce::File& file) {
                                if (safe == nullptr)
                                    return;
                                if (const auto s = app.song (song))
                                    app.exportSong (*s, selection, format, file);
                            });
}

void ExportMenu::resized() { exportButton.setBounds (getLocalBounds()); }
} // namespace gc::gui
