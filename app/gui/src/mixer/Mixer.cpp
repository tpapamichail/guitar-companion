#include "gc/gui/mixer/Mixer.h"

#include "gc/gui/DisplayNames.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/practice/PracticeFormat.h"

namespace gc::gui
{
namespace
{
constexpr int padding = 16;
constexpr int spacing = 12;
constexpr int headerHeight = 24;
constexpr int toggleHeight = 22;
constexpr int spinnerSize = 14;

juce::Font titleFont() { return Typography::font (TextStyle::title3, FontWeight::semibold); }

/** The header's leading glyphs: the disclosure chevron (12 pt column) and
    "slider.vertical.3", 8 pt apart (Swift HStack(spacing: 8) + Label). */
constexpr float headerGlyphWidth = 12.0f + 8.0f + 16.0f;
juce::Path headerGlyph (juce::Rectangle<float> r, bool open)
{
    const auto cy = r.getCentreY();
    auto p = practice::glyphs::chevron (juce::Rectangle<float> (r.getX(), cy - 6.0f, 12.0f, 12.0f).reduced (1.5f), open);
    p.addPath (practice::glyphs::mixerSliders ({ r.getX() + 20.0f, cy - 8.0f, 16.0f, 16.0f }));
    return p;
}

juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

int toggleWidth (const juce::ToggleButton& button)
{
    // Label, then the switch (GcLookAndFeel draws switch-style toggles in the body font).
    return practice::textWidth (Typography::font (TextStyle::body), button.getButtonText()) + 44;
}

void paintSpinner (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour colour)
{
    if (area.isEmpty())
        return;
    const auto box = area.toFloat().withSizeKeepingCentre (12.0f, 12.0f);
    juce::Path arc;
    arc.addCentredArc (box.getCentreX(), box.getCentreY(), 5.5f, 5.5f, 0.0f, 0.0f, 4.7f, true);
    g.setColour (colour);
    g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

Mixer::Mixer (app::AppController& controller)
    : app (controller), header ("mixerHeader", {}), mixButton ("mixMenu", {})
{
    setComponentID ("mixer");
    expanded = ! app.focusMode(); // .onAppear { if focusMode { expanded = false } }

    header.setFont (titleFont());
    header.setGlyphSize (headerGlyphWidth);
    header.onClick = [this] { setExpanded (! expanded); };
    mixButton.setBordered (true);
    mixButton.setMenuIndicator (practice::IconButton::MenuIndicator::badge);
    mixButton.setFont (Typography::font (TextStyle::body));
    mixButton.onClick = [this] {
        mixMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mixButton));
    };

    stabilize.setComponentID ("stabilizeBacking");
    leveling.setComponentID ("vocalLeveling");
    Theme::setStyle (stabilize, Theme::switchStyle); // .toggleStyle(.switch)
    Theme::setStyle (leveling, Theme::switchStyle);
    stabilize.onClick = [this] {
        const auto on = stabilize.getToggleState();
        app.updateMixer ([on] (MixerState& state) { state.stabilizeBacking = on; });
    };
    leveling.onClick = [this] { app.setVocalLeveling (leveling.getToggleState()); };

    addAndMakeVisible (header);
    addAndMakeVisible (mixButton);
    addChildComponent (stabilize);
    addChildComponent (leveling);

    app.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
    startTimerHz (20);
}

Mixer::~Mixer()
{
    stopTimer();
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

std::optional<Song> Mixer::currentSong() const
{
    const auto& id = app.loadedSongID();
    return id ? app.song (*id) : std::nullopt;
}

void Mixer::setExpanded (bool shouldExpand)
{
    expanded = shouldExpand;
    refresh();
}

std::vector<StemKind> Mixer::stripOrder() const { return order; }

ChannelStrip* Mixer::strip (StemKind kind) const
{
    for (const auto& s : strips)
        if (s->kind() == kind)
            return s.get();
    return nullptr;
}

bool Mixer::levelingInOneRow (int width) const
{
    auto total = toggleWidth (leveling) + spinnerSize + 8;
    if (stabilize.isVisible())
        total += 20 + toggleWidth (stabilize) + spinnerSize + 8;
    return total <= width - 2 * padding;
}

int Mixer::levelingHeight (int width) const
{
    if (! leveling.isVisible())
        return 0;
    return stabilize.isVisible() && ! levelingInOneRow (width) ? 2 * toggleHeight + 8 : toggleHeight;
}

int Mixer::preferredHeight (int width) const
{
    if (! app.mixer())
        return 0;
    auto height = 2 * padding + headerHeight;
    if (! expanded)
        return height;
    if (const auto leveled = levelingHeight (width); leveled > 0)
        height += spacing + leveled;
    height += static_cast<int> (strips.size()) * (spacing + ChannelStrip::preferredHeight);
    return height;
}

void Mixer::refresh()
{
    const auto& mixer = app.mixer();
    const auto wanted = mixer ? mixer->practiceOrder() : std::vector<StemKind> {};
    if (wanted != order)
    {
        // Strips are replaced only when the stems change (another song), never from their own callbacks.
        order = wanted;
        strips.clear();
        for (auto kind : order)
        {
            strips.push_back (std::make_unique<ChannelStrip> (app, kind));
            addChildComponent (*strips.back());
        }
    }
    for (auto& s : strips)
    {
        s->refresh();
        s->setVisible (expanded);
    }

    header.setText (gc::tr ("Mixer"));
    header.setGlyph ([open = expanded] (juce::Rectangle<float> r) { return headerGlyph (r, open); });
    const auto song = currentSong();
    mixButton.setText (mixer ? practice::mixMenuTitle (*mixer, song ? song->mixes : std::vector<SavedMix> {}) : juce::String());

    const auto hasVocals = mixer && mixer->channels.count (StemKind::vocals) > 0;
    const auto recording = app.studioHooks().isRecording();
    leveling.setButtonText (gc::tr ("Even out vocal volume"));
    leveling.setTooltip (gc::tr ("Raises quiet vocal phrases and tames loud ones while you listen. The stem file is not changed."));
    stabilize.setButtonText (gc::tr ("Steady music during vocals"));
    stabilize.setTooltip (gc::tr ("Gently lifts the backing when it dips during singing. Applies to playback, Backing Track "
                                  "and Current Mix exports."));
    leveling.setVisible (expanded && hasVocals);
    stabilize.setVisible (expanded && hasVocals && mixer->channels.size() > 1);
    leveling.setEnabled (! recording);
    stabilize.setEnabled (! recording);
    leveling.setToggleState (mixer && mixer->vocalLeveling, juce::dontSendNotification);
    stabilize.setToggleState (mixer && mixer->stabilizeBacking, juce::dontSendNotification);

    resized();
    repaint();
    const auto height = preferredHeight (getWidth() > 0 ? getWidth() : 930);
    if (height != lastPreferredHeight)
    {
        lastPreferredHeight = height;
        if (onPreferredHeightChanged)
            onPreferredHeightChanged();
    }
}

juce::PopupMenu Mixer::mixMenu()
{
    juce::PopupMenu menu;
    const auto& mixer = app.mixer();
    if (! mixer)
        return menu;
    const auto song = currentSong();
    const auto mixes = song ? song->mixes : std::vector<SavedMix> {};
    const auto stems = mixer->stems();
    const auto matching = matchingPreset (*mixer);

    menu.addSectionHeader (gc::tr ("Presets"));
    for (const auto preset : allPracticePresets)
    {
        const auto missing = missingStems (preset, stems);
        menu.addItem (displayName (preset), missing.empty(), matching == preset, [this, preset] { app.applyPreset (preset); });
    }
    if (mixer->channels.count (StemKind::guitar) == 0)
        menu.addItem (gc::tr ("Guitar presets need 6-stem separation"), false, false, std::function<void()> {});

    menu.addSectionHeader (gc::tr ("My Mixes"));
    const auto savedMatch = practice::matchingMix (*mixer, mixes);
    for (const auto& mix : mixes)
        menu.addItem (utf8 (mix.name), true, savedMatch && savedMatch->id == mix.id, [this, mix] { app.apply (mix); });
    menu.addItem (gc::tr ("Save Current Mix"), [this] { app.saveCurrentMix(); });
    if (! mixes.empty() && song)
    {
        juce::PopupMenu manage;
        for (const auto& mix : mixes)
        {
            juce::PopupMenu actions;
            actions.addItem (gc::tr ("Rename…"), [this, mix] { renameMix (mix); });
            actions.addItem (gc::tr ("Delete"), [this, mix] {
                if (const auto current = currentSong())
                    app.remove (mix, *current);
            });
            manage.addSubMenu (utf8 (mix.name), actions);
        }
        menu.addSubMenu (gc::tr ("Manage"), manage);
    }
    return menu;
}

void Mixer::renameMix (const SavedMix& mix)
{
    renameDialog = std::make_unique<juce::AlertWindow> (gc::tr ("Rename Mix"), juce::String(), juce::MessageBoxIconType::NoIcon, this);
    renameDialog->addTextEditor ("name", utf8 (mix.name), gc::tr ("Name"));
    renameDialog->addButton (gc::tr ("Rename"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameDialog->addButton (gc::tr ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<Mixer> safe (this);
    renameDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe, mix] (int result) {
        if (safe == nullptr || safe->renameDialog == nullptr)
            return;
        const auto name = safe->renameDialog->getTextEditorContents ("name");
        safe->renameDialog.reset();
        if (result == 1)
            if (const auto song = safe->currentSong())
                safe->app.rename (mix, name.toStdString(), *song);
    }));
}

void Mixer::resized()
{
    auto bounds = getLocalBounds().reduced (padding);
    auto top = bounds.removeFromTop (headerHeight);
    const auto menuWidth = juce::jmin (mixButton.idealWidth(), top.getWidth() / 2);
    mixButton.setBounds (top.removeFromRight (menuWidth).withSizeKeepingCentre (menuWidth, 22));
    header.setBounds (top.withWidth (juce::jmin (header.idealWidth(), top.getWidth())));
    stabilizeSpinner = levelingSpinner = {};
    if (! expanded)
        return;

    if (const auto leveled = levelingHeight (getWidth()); leveled > 0)
    {
        bounds.removeFromTop (spacing);
        auto area = bounds.removeFromTop (leveled);
        const auto place = [] (juce::Rectangle<int>& row, juce::ToggleButton& toggle, juce::Rectangle<int>& spinner) {
            toggle.setBounds (row.removeFromLeft (juce::jmin (toggleWidth (toggle), row.getWidth())).withHeight (toggleHeight));
            row.removeFromLeft (8);
            spinner = row.removeFromLeft (spinnerSize).withHeight (toggleHeight);
            row.removeFromLeft (20);
        };
        auto row = area.removeFromTop (toggleHeight);
        if (stabilize.isVisible())
        {
            place (row, stabilize, stabilizeSpinner);
            if (! levelingInOneRow (getWidth()))
            {
                area.removeFromTop (8);
                row = area.removeFromTop (toggleHeight);
            }
        }
        place (row, leveling, levelingSpinner);
    }
    for (auto& s : strips)
    {
        bounds.removeFromTop (spacing);
        s->setBounds (bounds.removeFromTop (ChannelStrip::preferredHeight));
    }
}

void Mixer::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    if (expanded && app.backingInProgress())
        paintSpinner (g, stabilizeSpinner, secondary);
    if (expanded && app.isLevelingVocals())
        paintSpinner (g, levelingSpinner, secondary);
}

void Mixer::appControllerChanged() { refresh(); }

void Mixer::languageChanged() { refresh(); }

void Mixer::timerCallback()
{
    if (! expanded)
        return;
    for (auto& s : strips)
        s->updateMeter();
}
} // namespace gc::gui
