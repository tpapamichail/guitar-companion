#include "gc/gui/studio/TakesView.h"
#include "gc/gui/Typography.h"

#include "gc/gui/Theme.h"
#include "gc/gui/studio/StudioFormat.h"

#include <algorithm>

namespace gc::gui
{
namespace
{
const juce::Colour recordRed (0xffe5484d);
constexpr int padding = 16, headerHeight = 30, rowHeight = 44, rowSpacing = 4, emptyHeight = 40;

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

/** SF Symbols "speaker.wave.2.fill" / "speaker.slash.fill" stand-in. */
class SpeakerButton final : public juce::Button
{
public:
    SpeakerButton() : juce::Button ({}) {}
    bool muted = false;

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto area = getLocalBounds().toFloat().withSizeKeepingCentre (18, 14);
        juce::Path speaker;
        speaker.addRectangle (area.getX(), area.getCentreY() - 2.5f, 3.5f, 5.0f);
        speaker.addTriangle (area.getX() + 2.5f, area.getCentreY(), area.getX() + 8.0f, area.getY(),
                             area.getX() + 8.0f, area.getBottom());
        auto colour = muted ? Theme::colour (*this, secondaryTextColourId) : Theme::colour (*this, accentColourId);
        if (isMouseOver)
            colour = colour.brighter (0.1f);
        g.setColour (colour);
        g.fillPath (speaker);
        const juce::PathStrokeType stroke (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        if (muted)
        {
            g.drawLine (area.getX() + 10, area.getY() + 3, area.getRight() - 1, area.getBottom() - 3, 1.4f);
            g.drawLine (area.getX() + 10, area.getBottom() - 3, area.getRight() - 1, area.getY() + 3, 1.4f);
            return;
        }
        for (float r : { 4.0f, 7.5f })
        {
            juce::Path wave;
            wave.addCentredArc (area.getX() + 8.0f, area.getCentreY(), r, r, 0.0f, 0.75f, 2.39f, true);
            g.strokePath (wave, stroke);
        }
    }
};
} // namespace

// MARK: - RecordButton

RecordButton::RecordButton (app::StudioController& controller) : studio (controller)
{
    setComponentID ("record");
    onClick = [this] { studio.toggleRecording(); };
    studio.addListener (this);
    gc::Localization::shared().addListener (this);
    refresh();
}

RecordButton::~RecordButton()
{
    gc::Localization::shared().removeListener (this);
    studio.removeListener (this);
}

int RecordButton::idealWidth() const
{
    const juce::Font font (Typography::font (TextStyle::body, FontWeight::semibold));
    const auto widest = std::max (juce::GlyphArrangement::getStringWidthInt (font, gc::tr ("Record")),
                                  juce::GlyphArrangement::getStringWidthInt (font, gc::tr ("Stop Recording")));
    return widest + 52;
}

void RecordButton::paintButton (juce::Graphics& g, bool isMouseOver, bool isButtonDown)
{
    // A red borderedProminent button with "record.circle" / "stop.circle.fill".
    const auto alpha = isEnabled() ? 1.0f : 0.45f;
    auto fill = recordRed;
    if (isButtonDown)
        fill = fill.darker (0.15f);
    else if (isMouseOver)
        fill = fill.brighter (0.06f);
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (bounds, 6.0f);

    const juce::Font font (Typography::font (TextStyle::body, FontWeight::semibold));
    const auto textWidth = juce::GlyphArrangement::getStringWidth (font, getButtonText());
    const auto contentWidth = 14.0f + 6.0f + textWidth;
    auto content = bounds.withSizeKeepingCentre (contentWidth, bounds.getHeight());
    const auto icon = content.removeFromLeft (14).withSizeKeepingCentre (14, 14);
    g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
    if (studio.isRecording())
    {
        g.fillEllipse (icon);
        g.setColour (fill);
        g.fillRoundedRectangle (icon.withSizeKeepingCentre (5.5f, 5.5f), 1.0f);
    }
    else
    {
        g.drawEllipse (icon.reduced (0.75f), 1.5f);
        g.fillEllipse (icon.withSizeKeepingCentre (6.5f, 6.5f));
    }
    g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
    g.setFont (font);
    content.removeFromLeft (6);
    g.drawText (getButtonText(), content, juce::Justification::centredLeft, false);
}

void RecordButton::studioChanged() { refresh(); }
void RecordButton::languageChanged() { refresh(); }

void RecordButton::refresh()
{
    const bool recording = studio.isRecording();
    setButtonText (recording ? gc::tr ("Stop Recording") : gc::tr ("Record"));
    const auto reason = studio.recordingBlockReason();
    setEnabled (recording || ! reason);
    setTooltip (reason && ! recording ? utf8 (*reason) : gc::tr ("Record a take (R)"));
}

// MARK: - Row

class TakesView::Row final : public juce::Component
{
public:
    Row (TakesView& owner, const Take& t) : view (owner), take (t)
    {
        const auto id = juce::String (take.id.lowerString());
        mute.setComponentID ("takeMute." + id);
        name.setComponentID ("takeName." + id);
        details.setComponentID ("takeDetails." + id);
        volume.setComponentID ("takeVolume." + id);
        menu.setComponentID ("takeMenu." + id);

        mute.onClick = [this] {
            view.update (take.id, [] (Take& edited) { edited.isMuted = ! edited.isMuted; });
        };
        name.setFont (Typography::font (TextStyle::body, FontWeight::medium));
        details.setFont (Typography::font (TextStyle::caption));
        for (auto* l : { &name, &details })
        {
            l->setBorderSize ({});
            l->setInterceptsMouseClicks (false, false);
        }
        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRange (0.0, 1.5);
        volume.textFromValueFunction = [] (double v) { return StudioFormat::percent ((float) v); };
        volume.onValueChange = [this] {
            const auto value = static_cast<float> (volume.getValue());
            view.update (take.id, [value] (Take& edited) { edited.volume = value; });
        };
        menu.setButtonText (juce::String::fromUTF8 ("\xe2\x8b\xaf"));
        menu.onClick = [this] {
            juce::PopupMenu popup;
            popup.addItem (gc::tr ("Rename…"), [this] { view.showRename (take.id); });
            popup.addItem (gc::tr ("Delete…"), [this] { view.showDelete (take.id); });
            popup.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menu));
        };
        for (auto* c : std::initializer_list<juce::Component*> { &mute, &name, &details, &volume, &menu })
            addAndMakeVisible (*c);
        lookAndFeelChanged();
        set (take);
    }

    void set (const Take& t)
    {
        take = t;
        mute.muted = take.isMuted;
        mute.setTooltip (take.isMuted ? gc::tr ("Unmute") : gc::tr ("Mute"));
        mute.setTitle (mute.getTooltip()); // Swift accessibilityLabel
        menu.setTitle (gc::tr ("Take options"));
        mute.repaint();
        name.setText (utf8 (take.name), juce::dontSendNotification);
        details.setText (StudioFormat::takeDetails (take), juce::dontSendNotification);
        volume.setValue (take.volume, juce::dontSendNotification);
        volume.setTooltip (gc::tr ("Take volume"));
        volume.setTitle (gc::tr ("Take volume"));
    }

    void lookAndFeelChanged() override
    {
        name.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId));
        details.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
        volume.setColour (juce::Slider::backgroundColourId, Theme::colour (*this, secondaryTextColourId).withMultipliedAlpha (0.25f));
        volume.setColour (juce::Slider::thumbColourId, Theme::colour (*this, inkColourId));
    }

    void resized() override
    {
        auto area = getLocalBounds();
        mute.setBounds (area.removeFromLeft (24));
        area.removeFromLeft (12);
        menu.setBounds (area.removeFromRight (30).withSizeKeepingCentre (30, 24));
        area.removeFromRight (8);
        volume.setBounds (area.removeFromRight (140));
        area.removeFromRight (12);
        name.setBounds (area.removeFromTop (getHeight() / 2).withTrimmedTop (4));
        details.setBounds (area.withTrimmedBottom (4));
    }

    TakesView& view;
    Take take;
    SpeakerButton mute;
    juce::Label name, details;
    juce::Slider volume;
    juce::TextButton menu;
};

// MARK: - TakesView

TakesView::TakesView (app::AppController& appController, app::StudioController& studioController, Uuid songID)
    : app (appController), studio (studioController), song (songID), recordButton (studioController)
{
    setComponentID ("takes");
    header.setComponentID ("takesHeader");
    header.onClick = [this] { setExpanded (header.getToggleState()); };
    addAndMakeVisible (header);
    count.setComponentID ("takeCount");
    savingLabel.setComponentID ("takeSaving");
    emptyLabel.setComponentID ("takesEmpty");
    count.setFont (Typography::font (TextStyle::title3, FontWeight::semibold));
    savingLabel.setFont (Typography::font (TextStyle::caption));
    savingLabel.setJustificationType (juce::Justification::centredRight);
    emptyLabel.setFont (Typography::font (TextStyle::body));
    emptyLabel.setJustificationType (juce::Justification::topLeft);
    for (auto* l : { &count, &savingLabel, &emptyLabel })
    {
        l->setBorderSize ({});
        l->setInterceptsMouseClicks (false, false);
        addChildComponent (*l);
    }
    count.setVisible (true);
    addAndMakeVisible (recordButton);

    if (auto current = app.song (song))
        lastCount = current->takes.size();
    app.addListener (this);
    studio.addListener (this);
    gc::Localization::shared().addListener (this);
    lookAndFeelChanged();
    refresh();
}

TakesView::~TakesView()
{
    gc::Localization::shared().removeListener (this);
    studio.removeListener (this);
    app.removeListener (this);
}

void TakesView::setSong (const Uuid& songID)
{
    song = songID;
    lastCount = app.song (song) ? app.song (song)->takes.size() : 0;
    refresh();
}

void TakesView::setExpanded (bool shouldExpand)
{
    if (expanded == shouldExpand)
        return;
    expanded = shouldExpand;
    refresh();
}

std::optional<Take> TakesView::take (const Uuid& takeID) const
{
    if (auto current = app.song (song))
        for (const auto& t : current->takes)
            if (t.id == takeID)
                return t;
    return std::nullopt;
}

void TakesView::update (const Uuid& takeID, const std::function<void (Take&)>& change)
{
    auto current = app.song (song);
    auto found = take (takeID);
    if (current && found)
        app.updateTake (*found, *current, change);
}

void TakesView::rename (const Uuid& takeID, const juce::String& name)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty())
        return;
    update (takeID, [&] (Take& t) { t.name = trimmed.toStdString(); });
}

void TakesView::remove (const Uuid& takeID)
{
    auto current = app.song (song);
    auto found = take (takeID);
    if (current && found)
        app.deleteTake (*found, *current);
}

void TakesView::showRename (const Uuid& takeID)
{
    const auto found = take (takeID);
    if (! found)
        return;
    dialog = std::make_unique<juce::AlertWindow> (gc::tr ("Rename Take"), juce::String(), juce::MessageBoxIconType::NoIcon, this);
    dialog->addTextEditor ("name", utf8 (found->name), gc::tr ("Name"));
    dialog->addButton (gc::tr ("Rename"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton (gc::tr ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, takeID, safe = SafePointer<TakesView> (this)] (int result) {
        if (safe == nullptr || dialog == nullptr)
            return;
        const auto name = dialog->getTextEditorContents ("name");
        if (result == 1)
            rename (takeID, name);
        dialog.reset();
    }));
}

void TakesView::showDelete (const Uuid& takeID)
{
    auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon,
                                                                  gc::tr ("Delete this take?"),
                                                                  gc::tr ("The recording is removed from the library."),
                                                                  gc::tr ("Delete"), gc::tr ("Cancel"), this);
    juce::AlertWindow::showAsync (options, [takeID, safe = SafePointer<TakesView> (this)] (int result) {
        if (safe != nullptr && result == 1)
            safe->remove (takeID);
    });
}

void TakesView::appControllerChanged() { refresh(); }
void TakesView::studioChanged() { refresh(); }
void TakesView::languageChanged() { refresh(); }

void TakesView::refresh()
{
    const auto current = app.song (song);
    const auto takes = current ? current->takes : std::vector<Take> {};
    if (takes.size() > lastCount)
        expanded = true; // Swift: onChange(of: song.takes.count) expands on a new take
    lastCount = takes.size();

    header.setButtonText (gc::tr ("Takes"));
    header.setToggleState (expanded, juce::dontSendNotification);
    count.setText (juce::String ((int) takes.size()), juce::dontSendNotification);
    savingLabel.setText (gc::tr ("Saving take…"), juce::dontSendNotification);
    savingLabel.setVisible (studio.isProcessingTake());
    emptyLabel.setText (gc::tr ("Record yourself playing along. Takes are aligned to the song and play back with the stems."),
                        juce::dontSendNotification);
    emptyLabel.setVisible (expanded && takes.empty());

    // Rows follow the takes (kept when the same take is still there, so sliders keep their drag).
    std::vector<std::unique_ptr<Row>> kept;
    for (const auto& t : takes)
    {
        auto existing = std::find_if (rows.begin(), rows.end(), [&] (const auto& r) { return r != nullptr && r->take.id == t.id; });
        if (existing != rows.end())
        {
            (*existing)->set (t);
            kept.push_back (std::move (*existing));
        }
        else
        {
            kept.push_back (std::make_unique<Row> (*this, t));
            addChildComponent (*kept.back());
        }
    }
    rows = std::move (kept);
    for (auto& row : rows)
        row->setVisible (expanded);

    const auto height = preferredHeight();
    if (getWidth() > 0 && getHeight() != height)
    {
        setSize (getWidth(), height);
        if (onHeightChanged)
            onHeightChanged();
    }
    else
        resized();
    repaint();
}

int TakesView::preferredHeight() const
{
    int height = padding + headerHeight + padding;
    if (! expanded)
        return height;
    const auto n = app.song (song) ? app.song (song)->takes.size() : 0;
    height += 12 + (n == 0 ? emptyHeight : (int) n * (rowHeight + rowSpacing) - rowSpacing);
    return height;
}

void TakesView::resized()
{
    auto area = getLocalBounds().reduced (padding);
    auto top = area.removeFromTop (headerHeight);
    const auto recordWidth = recordButton.idealWidth();
    recordButton.setBounds (top.removeFromRight (recordWidth).withSizeKeepingCentre (recordWidth, 28));
    top.removeFromRight (10);
    savingLabel.setBounds (top.removeFromRight (130));
    const auto headerWidth = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::title3, FontWeight::semibold),
                                                                         header.getButtonText()) + 24;
    header.setBounds (top.removeFromLeft (std::min (headerWidth, top.getWidth())));
    count.setBounds (top.removeFromLeft (40));
    if (! expanded)
        return;
    area.removeFromTop (12);
    if (emptyLabel.isVisible())
        emptyLabel.setBounds (area.removeFromTop (emptyHeight));
    for (auto& row : rows)
    {
        row->setBounds (area.removeFromTop (rowHeight));
        area.removeFromTop (rowSpacing);
    }
}

void TakesView::lookAndFeelChanged()
{
    count.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    savingLabel.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
    emptyLabel.setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
}

void TakesView::paint (juce::Graphics& g)
{
    paintCard (g, *this, getLocalBounds(), false);
}
} // namespace gc::gui
