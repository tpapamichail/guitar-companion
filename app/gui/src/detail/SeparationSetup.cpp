#include "gc/gui/DisplayNames.h"
#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"
#include "gc/gui/detail/DetailViews.h"

namespace gc::gui
{
namespace
{
    constexpr int padding = 20;
    constexpr int spacing = 14;

    juce::String goalTitle (PracticeGoal goal)
    {
        switch (goal)
        {
            case PracticeGoal::playAlong: return gc::tr ("Play along with the band");
            case PracticeGoal::studyGuitar: return gc::tr ("Study the guitar part");
            case PracticeGoal::backing: return gc::tr ("Remove vocals");
            case PracticeGoal::rhythm: return gc::tr ("Play with drums and bass");
        }
        return {};
    }

    juce::String goalID (PracticeGoal goal)
    {
        switch (goal)
        {
            case PracticeGoal::playAlong: return "playAlong";
            case PracticeGoal::studyGuitar: return "studyGuitar";
            case PracticeGoal::backing: return "backing";
            case PracticeGoal::rhythm: return "rhythm";
        }
        return {};
    }

    /** Stand-ins for the SF Symbols guitars / headphones / mic.slash / music.note.list. */
    void drawGoalSymbol (juce::Graphics& g, PracticeGoal goal, juce::Rectangle<float> r)
    {
        const juce::PathStrokeType stroke (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path p;
        switch (goal)
        {
            case PracticeGoal::playAlong: g.fillPath (Theme::guitarGlyph (r)); return;
            case PracticeGoal::studyGuitar:
                p.addCentredArc (r.getCentreX(), r.getCentreY() + 2.0f, r.getWidth() * 0.4f, r.getHeight() * 0.4f, 0.0f,
                                 -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (p, stroke);
                g.fillRoundedRectangle (r.getX() + 1.0f, r.getCentreY() + 1.0f, 5.0f, r.getHeight() * 0.38f, 2.0f);
                g.fillRoundedRectangle (r.getRight() - 6.0f, r.getCentreY() + 1.0f, 5.0f, r.getHeight() * 0.38f, 2.0f);
                return;
            case PracticeGoal::backing:
                p.addRoundedRectangle (r.getCentreX() - 4.0f, r.getY() + 1.0f, 8.0f, r.getHeight() * 0.55f, 4.0f);
                p.addCentredArc (r.getCentreX(), r.getY() + r.getHeight() * 0.42f, 7.0f, 6.5f, 0.0f,
                                 juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi * 3.0f, true);
                p.startNewSubPath (r.getCentreX(), r.getY() + r.getHeight() * 0.8f);
                p.lineTo (r.getCentreX(), r.getBottom() - 1.0f);
                p.startNewSubPath (r.getX() + 2.0f, r.getY() + 2.0f);
                p.lineTo (r.getRight() - 2.0f, r.getBottom() - 2.0f);
                g.strokePath (p, stroke);
                return;
            case PracticeGoal::rhythm:
                for (int i = 0; i < 3; ++i)
                {
                    const auto y = r.getY() + 3.0f + static_cast<float> (i) * 6.0f;
                    p.startNewSubPath (r.getX() + 1.0f, y);
                    p.lineTo (r.getX() + r.getWidth() * 0.5f, y);
                }
                p.startNewSubPath (r.getRight() - 4.0f, r.getBottom() - 4.0f);
                p.lineTo (r.getRight() - 4.0f, r.getY() + 2.0f);
                g.strokePath (p, stroke);
                g.fillEllipse (r.getRight() - 11.0f, r.getBottom() - 7.0f, 8.0f, 6.0f);
                return;
        }
    }
} // namespace

juce::String modelNote (const worker::SeparationModel& model)
{
    if (model.isInstalled)
        return gc::tr ("Installed");
    if (model.requiresConversion)
        return gc::tr ("First use downloads about {1} MB and converts it for the GPU once, then works offline",
                       juce::String (model.approxDownloadMB));
    return gc::tr ("Downloads about {1} MB on first use, then works offline", juce::String (model.approxDownloadMB));
}

// MARK: EngineChoice

EngineChoice::EngineChoice (app::AppController& controller) : app (controller)
{
    setName ("EngineChoice");
    title.setFont (Typography::font (TextStyle::body));
    addAndMakeVisible (title);
    backend.setComponentID ("engine.backend");
    device.setComponentID ("engine.device");
    for (auto* box : { &backend, &device })
    {
        box->onChange = [this] { choose(); };
        addAndMakeVisible (*box);
    }
    relabel();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    setSize (420, 26);
}

EngineChoice::~EngineChoice()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

void EngineChoice::languageChanged() { relabel(); }

void EngineChoice::relabel()
{
    title.setText (gc::tr ("AI Engine"), juce::dontSendNotification);
    const auto id = [] (auto value) { return 1 + static_cast<int> (value); };
    backend.clear (juce::dontSendNotification);
    backend.addItem (gc::tr ("Automatic"), id (worker::WorkerBackend::automatic));
#if JUCE_MAC
    backend.addItem (gc::tr ("MLX (Apple Silicon)"), id (worker::WorkerBackend::mlx));
#endif
    backend.addItem (gc::tr ("PyTorch"), id (worker::WorkerBackend::torch));
    device.clear (juce::dontSendNotification);
    device.addItem (gc::tr ("Automatic"), id (worker::WorkerDevice::automatic));
    device.addItem (gc::tr ("CPU"), id (worker::WorkerDevice::cpu));
#if ! JUCE_MAC
    device.addItem (gc::tr ("NVIDIA GPU (CUDA)"), id (worker::WorkerDevice::cuda));
#endif
    backend.setTooltip (gc::tr ("Backend"));
    device.setTooltip (gc::tr ("Device"));
    backend.setTitle (gc::tr ("Backend"));
    device.setTitle (gc::tr ("Device"));
    update();
}

void EngineChoice::update()
{
    const auto& options = app.workerOptions();
    backend.setSelectedId (1 + static_cast<int> (options.backend), juce::dontSendNotification);
    device.setSelectedId (1 + static_cast<int> (options.device), juce::dontSendNotification);
    const auto busy = app.job().has_value();
    backend.setEnabled (! busy);
    device.setEnabled (! busy);
}

void EngineChoice::choose()
{
    auto options = app.workerOptions();
    if (backend.getSelectedId() > 0)
        options.backend = static_cast<worker::WorkerBackend> (backend.getSelectedId() - 1);
    if (device.getSelectedId() > 0)
        options.device = static_cast<worker::WorkerDevice> (device.getSelectedId() - 1);
    if (options != app.workerOptions())
        app.setWorkerOptions (options);
}

void EngineChoice::lookAndFeelChanged() { title.setColour (juce::Label::textColourId, Theme::colour (*this, primaryTextColourId)); }

void EngineChoice::resized()
{
    auto bounds = getLocalBounds();
    title.setBounds (bounds.removeFromLeft (juce::jmax (90, juce::GlyphArrangement::getStringWidthInt (title.getFont(), title.getText()) + 12)));
    backend.setBounds (bounds.removeFromLeft (juce::jmin (180, bounds.getWidth() / 2)).reduced (0, 1));
    bounds.removeFromLeft (8);
    device.setBounds (bounds.removeFromLeft (juce::jmin (180, bounds.getWidth())).reduced (0, 1));
}

// MARK: Goal button

class SeparationSetup::GoalButton final : public juce::Button
{
public:
    explicit GoalButton (PracticeGoal g) : juce::Button (goalID (g)), goal (g)
    {
        setComponentID ("setup.goal." + goalID (g));
        setToggleable (true); // a screen reader announces the chosen goal
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const auto selected = getToggleState();
        const auto ink = Theme::colour (*this, inkColourId);
        const auto secondary = Theme::colour (*this, secondaryTextColourId);
        g.setColour (selected ? Theme::colour (*this, accentColourId).withAlpha (0.13f)
                              : secondary.withMultipliedAlpha (over && isEnabled() ? 0.12f : 0.07f));
        g.fillRoundedRectangle (bounds, 9.0f);
        if (selected)
        {
            g.setColour (ink);
            g.drawRoundedRectangle (bounds, 9.0f, 1.0f);
        }
        const auto alpha = isEnabled() ? 1.0f : 0.45f;
        auto area = getLocalBounds().reduced (12);
        g.setColour (ink.withMultipliedAlpha (alpha));
        drawGoalSymbol (g, goal, area.removeFromLeft (26).withSizeKeepingCentre (24, 24).toFloat());
        area.removeFromLeft (10);

        auto check = area.removeFromRight (20).withSizeKeepingCentre (18, 18).toFloat();
        if (selected)
        {
            g.setColour (ink);
            g.fillEllipse (check);
            juce::Path tick;
            tick.startNewSubPath (check.getX() + 4.5f, check.getCentreY());
            tick.lineTo (check.getCentreX() - 1.0f, check.getBottom() - 5.0f);
            tick.lineTo (check.getRight() - 4.0f, check.getY() + 5.0f);
            g.setColour (Theme::colour (*this, panelBackgroundColourId));
            g.strokePath (tick, juce::PathStrokeType (1.8f));
        }
        else
        {
            g.setColour (secondary.withMultipliedAlpha (alpha));
            g.drawEllipse (check.reduced (0.5f), 1.2f);
        }
        area.removeFromRight (6);
        auto text = area.withSizeKeepingCentre (area.getWidth(), 36);
        g.setColour (Theme::colour (*this, primaryTextColourId).withMultipliedAlpha (alpha));
        g.setFont (Typography::font (TextStyle::body, FontWeight::semibold));
        g.drawFittedText (goalTitle (goal), text.removeFromTop (18), juce::Justification::centredLeft, 1, 0.8f);
        g.setColour (secondary.withMultipliedAlpha (alpha));
        g.setFont (Typography::font (TextStyle::caption));
        g.drawFittedText (subtitle, text, juce::Justification::centredLeft, 1, 0.9f);
    }

    PracticeGoal goal;
    juce::String subtitle;
};

// MARK: SeparationSetup

SeparationSetup::SeparationSetup (app::AppController& controller, Uuid songID, std::function<void()> cancelled)
    : app (controller), song (songID), onCancel (std::move (cancelled)), status (controller), engine (controller)
{
    setName ("SeparationSetup");
    title.setFont (Typography::font (TextStyle::title2, FontWeight::semibold));
    for (auto* label : { &modeLabel, &qualityLabel, &modelStems })
        label->setFont (Typography::font (TextStyle::body));
    for (auto* label : { &note, &blocked, &privacy, &studioNote })
        label->setFont (Typography::font (TextStyle::callout));
    modelName.setFont (Typography::font (TextStyle::body, FontWeight::medium));
    presetName.setFont (Typography::font (TextStyle::callout, FontWeight::medium));
    presetName.setJustificationType (juce::Justification::centredRight);
    note.setComponentID ("setup.note");
    blocked.setComponentID ("setup.blocked");
    presetName.setComponentID ("setup.preset");
    modelName.setComponentID ("setup.model");
    privacy.setComponentID ("setup.privacy");
    status.setComponentID ("setup.status");
    for (auto* label : { &title, &modeLabel, &qualityLabel, &modelName, &modelStems, &studioNote, &note, &presetName, &blocked, &privacy })
    {
        label->setMinimumHorizontalScale (1.0f);
        label->setJustificationType (label == &presetName ? juce::Justification::centredRight : juce::Justification::topLeft);
        addChildComponent (*label);
    }
    title.setVisible (true);
    privacy.setVisible (true);

    for (auto goal : allPracticeGoals)
    {
        auto button = std::make_unique<GoalButton> (goal);
        button->onClick = [this, goal] { app.chooseGoal (goal); };
        addChildComponent (*button);
        goals.push_back (std::move (button));
    }

    // DisclosureGroup: a chevron (right, down when open) before the label.
    advanced.setGlyphSize (10.0f);
    advanced.setFont (Typography::font (TextStyle::body));
    advanced.onClick = [this] { setAdvancedOpen (! advancedOpen); };
    addChildComponent (advanced);

    mode.setComponentID ("setup.mode");
    mode.onChange = [this] {
        const auto modes = app.selection().availableModes();
        const auto index = mode.getSelectedItemIndex();
        if (index >= 0 && index < static_cast<int> (modes.size()) && modes[static_cast<size_t> (index)] != app.mode())
            app.setMode (modes[static_cast<size_t> (index)]);
    };
    addChildComponent (mode);

    for (auto tier : allQualityTiers)
    {
        auto button = std::make_unique<juce::TextButton>();
        button->setComponentID ("setup.quality." + juce::String (std::string (toString (tier))));
        button->setClickingTogglesState (false);
        button->onClick = [this, tier] { app.setQuality (tier); };
        addChildComponent (*button);
        tiers.push_back (std::move (button));
    }
    tiers.front()->setConnectedEdges (juce::Button::ConnectedOnRight);

    // .borderedProminent, .controlSize(.large), "wand.and.stars".
    separate.setBordered (true);
    Theme::setStyle (separate, Theme::prominentStyle);
    separate.setTint (onAccentTextColourId);
    separate.setGlyphSize (15.0f);
    separate.setFont (Typography::font (TextStyle::body));
    separate.onClick = [this] {
        if (const auto s = app.song (song); s && canSeparate())
            app.startSeparation (*s);
    };
    addChildComponent (separate);
    cancel.setComponentID ("setup.cancel");
    cancel.onClick = [this] {
        if (onCancel)
            onCancel();
    };
    addChildComponent (cancel);
    addChildComponent (status);
    addChildComponent (engine);

    relabel();
    lookAndFeelChanged();
    app.addListener (this);
    gc::Localization::shared().addListener (this);
    update();
}

SeparationSetup::~SeparationSetup()
{
    gc::Localization::shared().removeListener (this);
    app.removeListener (this);
}

bool SeparationSetup::canSeparate() const
{
    const auto s = app.song (song);
    return ready && s && app.selection().model (app.mode(), app.quality()).has_value() && ! app.job().has_value()
           && app.canChangeSongFiles (*s);
}

juce::String SeparationSetup::blockedReason() const
{
    if (app.job())
        return gc::tr ("Another song is being separated.");
    if (const auto s = app.song (song); s && ! app.canChangeSongFiles (*s))
        return gc::tr ("Finish recording or saving before separating.");
    return {};
}

void SeparationSetup::setAdvancedOpen (bool open)
{
    advancedOpen = open;
    update();
}

void SeparationSetup::languageChanged()
{
    relabel();
    update();
}

void SeparationSetup::relabel()
{
    title.setText (gc::tr ("What do you want to do?"), juce::dontSendNotification);
    modeLabel.setText (gc::tr ("Stems"), juce::dontSendNotification);
    mode.setTitle (gc::tr ("Stems")); // Swift Picker("Stems")
    qualityLabel.setText (gc::tr ("Quality"), juce::dontSendNotification);
    studioNote.setText (gc::tr ("Studio Quality combines several models and takes longer."), juce::dontSendNotification);
    separate.setText (gc::tr ("Separate"));
    cancel.setButtonText (gc::tr ("Cancel"));
    privacy.setText (gc::tr ("Extract the original recorded parts locally on your computer. Nothing is uploaded."),
                     juce::dontSendNotification);
}

void SeparationSetup::update()
{
    const auto selection = app.selection();
    const auto modes = selection.availableModes();
    ready = app.workerStatus().state == app::WorkerStatus::State::ready && ! modes.empty();

    const auto available = availableGoals (selection);
    for (auto& button : goals)
    {
        const auto isAvailable = std::find (available.begin(), available.end(), button->goal) != available.end();
        button->setEnabled (isAvailable);
        button->setToggleState (app.practiceGoal() == button->goal, juce::dontSendNotification);
        button->subtitle = isAvailable ? displayName (modeFor (button->goal)) : gc::tr ("Model unavailable");
        button->setTitle (goalTitle (button->goal)); // the painted title and subtitle
        button->setDescription (button->subtitle);
        button->repaint();
    }

    advanced.setText (gc::tr ("Advanced settings"));
    advanced.setGlyph ([open = advancedOpen] (juce::Rectangle<float> r) { return practice::glyphs::chevron (r, open); });

    mode.clear (juce::dontSendNotification);
    for (size_t i = 0; i < modes.size(); ++i)
    {
        mode.addItem (displayName (modes[i]), static_cast<int> (i) + 1);
        if (modes[i] == app.mode())
            mode.setSelectedItemIndex (static_cast<int> (i), juce::dontSendNotification);
    }

    const auto offered = selection.availableTiers (app.mode());
    for (size_t i = 0; i < tiers.size(); ++i)
    {
        auto& button = *tiers[i];
        button.setButtonText (displayName (allQualityTiers[i]));
        button.setToggleState (allQualityTiers[i] == app.quality(), juce::dontSendNotification);
        button.setColour (juce::TextButton::buttonOnColourId, Theme::colour (*this, accentColourId).withAlpha (0.3f));
    }

    const auto chosen = selection.model (app.mode(), app.quality());
    if (chosen)
    {
        modelName.setText (juce::String::fromUTF8 (chosen->displayName.c_str()), juce::dontSendNotification);
        juce::StringArray names;
        for (auto stem : chosen->stems)
            names.add (displayName (stem));
        modelStems.setText (names.joinIntoString (juce::String::fromUTF8 (" · ")), juce::dontSendNotification);
        note.setText (modelNote (*chosen), juce::dontSendNotification);
    }

    for (auto& label : unavailable)
        removeChildComponent (label.get());
    unavailable.clear();
    for (const auto& model : selection.unavailableModels (app.mode()))
    {
        auto label = std::make_unique<juce::Label>();
        label->setFont (Typography::font (TextStyle::caption));
        label->setJustificationType (juce::Justification::topLeft);
        label->setMinimumHorizontalScale (1.0f);
        label->setText (gc::tr ("{1} needs the model converter. Run scripts/setup-worker.sh to install it.",
                                juce::String::fromUTF8 (model.displayName.c_str())),
                        juce::dontSendNotification);
        label->setColour (juce::Label::textColourId, Theme::colour (*this, secondaryTextColourId));
        addChildComponent (*label);
        unavailable.push_back (std::move (label));
    }

    presetName.setText (displayName (app.practiceGoal() ? presetFor (*app.practiceGoal()) : PracticePreset::originalMix),
                        juce::dontSendNotification);
    blocked.setText (blockedReason(), juce::dontSendNotification);
    separate.setEnabled (canSeparate());

    // Visibility per state.
    for (auto& button : goals)
        button->setVisible (ready);
    advanced.setVisible (ready);
    const auto showAdvanced = ready && advancedOpen;
    for (auto* c : std::initializer_list<juce::Component*> { &mode, &modeLabel })
        c->setVisible (showAdvanced);
    const auto showTiers = showAdvanced && offered.size() > 1;
    qualityLabel.setVisible (showTiers);
    for (size_t i = 0; i < tiers.size(); ++i)
        tiers[i]->setVisible (showTiers && std::find (offered.begin(), offered.end(), allQualityTiers[i]) != offered.end());
    modelName.setVisible (showAdvanced && chosen.has_value());
    modelStems.setVisible (showAdvanced && chosen.has_value());
    for (auto& label : unavailable)
        label->setVisible (showAdvanced);
    engine.setVisible (showAdvanced || ! ready);
    studioNote.setVisible (ready && chosen && app.quality() == QualityTier::studio);
    note.setVisible (ready && chosen.has_value());
    separate.setVisible (ready);
    cancel.setVisible (ready && onCancel != nullptr);
    presetName.setVisible (ready);
    blocked.setVisible (ready && blocked.getText().isNotEmpty());
    status.setVisible (! ready);

    if (getWidth() > 0)
        layoutFor (getWidth());
    repaint();
}

int SeparationSetup::layoutFor (int width)
{
    auto inner = juce::jmax (200, width - 2 * padding);
    int y = padding;
    const auto place = [&] (juce::Component& c, int h, int x = padding, int w = -1) {
        c.setBounds (x, y, w < 0 ? inner : w, h);
        y += h;
    };
    place (title, 28);
    y += spacing;
    if (ready)
    {
        const auto columnWidth = (inner - 8) / 2;
        int visibleGoals = 0;
        for (auto& button : goals)
        {
            const auto column = visibleGoals % 2, row = visibleGoals / 2;
            button->setBounds (padding + column * (columnWidth + 8), y + row * (68 + 8), columnWidth, 68);
            ++visibleGoals;
        }
        y += 2 * 68 + 8 + spacing;
        place (advanced, 26, padding - 4, juce::jmin (inner, advanced.idealWidth()));
        if (advancedOpen)
        {
            y += 8;
            const auto labelWidth = 70;
            modeLabel.setBounds (padding + 12, y, labelWidth, 26);
            mode.setBounds (padding + 12 + labelWidth, y, juce::jmin (280, inner - labelWidth - 12), 26);
            y += 26 + 10;
            if (qualityLabel.isVisible())
            {
                qualityLabel.setBounds (padding + 12, y, labelWidth, 26);
                auto x = padding + 12 + labelWidth;
                for (auto& button : tiers)
                    if (button->isVisible())
                    {
                        const auto w = juce::GlyphArrangement::getStringWidthInt (Typography::font (TextStyle::body), button->getButtonText()) + 28;
                        button->setBounds (x, y, w, 26);
                        x += w;
                    }
                y += 26 + 10;
            }
            if (modelName.isVisible())
            {
                modelName.setBounds (padding + 12, y, inner - 12, 20);
                y += 20;
                modelStems.setBounds (padding + 12, y, inner - 12, 20);
                y += 20 + 6;
            }
            for (auto& label : unavailable)
            {
                const auto h = fittedLabelHeight (*label, inner - 12);
                label->setBounds (padding + 12, y, inner - 12, h);
                y += h + 4;
            }
            engine.setBounds (padding + 12, y, inner - 12, 26);
            y += 26 + 8;
        }
        y += spacing - 8;
        if (studioNote.isVisible())
        {
            const auto h = fittedLabelHeight (studioNote, inner);
            place (studioNote, h);
            y += 6;
        }
        if (note.isVisible())
        {
            const auto h = fittedLabelHeight (note, inner);
            place (note, h);
            y += spacing;
        }
        const auto buttonWidth = separate.idealWidth() + 16; // .padding(.horizontal, 8)
        separate.setBounds (padding, y + 3, buttonWidth, 28);
        auto right = separate.getRight() + 10;
        if (cancel.isVisible())
        {
            cancel.setBounds (right, y + 2, 100, 30);
            right = cancel.getRight() + 10;
        }
        presetName.setBounds (right, y, padding + inner - right, 34);
        y += 34;
        if (blocked.isVisible())
        {
            y += 8;
            place (blocked, fittedLabelHeight (blocked, inner));
        }
        y += spacing;
    }
    else
    {
        place (status, 20, padding, juce::jmin (inner, 320));
        y += 10;
        place (engine, 26);
        y += spacing;
    }
    place (privacy, fittedLabelHeight (privacy, inner));
    y += padding;
    if (getHeight() != y || getWidth() != width)
        setSize (width, y);
    return y;
}

void SeparationSetup::paint (juce::Graphics& g)
{
    g.setColour (Theme::colour (*this, panelBackgroundColourId));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::corner);
}

void SeparationSetup::lookAndFeelChanged()
{
    const auto primary = Theme::colour (*this, primaryTextColourId);
    const auto secondary = Theme::colour (*this, secondaryTextColourId);
    for (auto* label : { &title, &modeLabel, &qualityLabel, &modelName, &studioNote, &blocked })
        label->setColour (juce::Label::textColourId, primary);
    for (auto* label : { &modelStems, &note, &privacy })
        label->setColour (juce::Label::textColourId, secondary);
    presetName.setColour (juce::Label::textColourId, Theme::colour (*this, inkColourId));
    for (auto& label : unavailable)
        label->setColour (juce::Label::textColourId, secondary);
}

void SeparationSetup::resized()
{
    if (getWidth() > 0)
        layoutFor (getWidth());
}
} // namespace gc::gui
