#include "gc/gui/settings/SettingsComponent.h"

#include "gc/gui/Theme.h"
#include "gc/gui/Typography.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gc::gui
{
namespace
{
using Language = gc::persist::LanguageSettings::Language;
using Mode = gc::persist::AppearanceSettings::Mode;
using Backend = gc::worker::WorkerBackend;
using Device = gc::worker::WorkerDevice;

constexpr Language languages[] = { Language::automatic, Language::greek, Language::english };
constexpr Mode modes[] = { Mode::system, Mode::light, Mode::dark };
constexpr const char* modeIds[] = { "appearance.system", "appearance.light", "appearance.dark" };
constexpr int width = 520, margin = 28, rowHeight = 36, titleHeight = 28, sectionGap = 22, labelWidth = 190, controlWidth = 250;

const juce::Colour unavailableOrange (0xfff2994a);

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

/** MLX runs only on Apple Silicon; the choice is offered there (or when it is the saved one). */
constexpr bool mlxAvailable()
{
#if JUCE_MAC && JUCE_ARM
    return true;
#else
    return false;
#endif
}
} // namespace

SettingsComponent::SettingsComponent (SettingsContext settingsContext, gc::Localization& strings)
    : context (std::move (settingsContext)), localization (strings)
{
    setComponentID ("settings");

    // General
    addLabel (languageLabel, "languageLabel");
    addLabel (appearanceLabel, "appearanceLabel");
    languageBox.setComponentID ("language");
    languageBox.onChange = [this] {
        const auto index = languageBox.getSelectedItemIndex();
        if (! updating && index >= 0 && index < (int) std::size (languages) && languages[index] != context.language.selection())
            context.language.setSelection (languages[index]); // relabels through the Localization listener
    };
    addAndMakeVisible (languageBox);
    for (size_t i = 0; i < appearanceButtons.size(); ++i)
    {
        auto& button = appearanceButtons[i];
        button.setComponentID (modeIds[i]);
        button.setRadioGroupId (2);
        button.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                  | (i + 1 < appearanceButtons.size() ? juce::Button::ConnectedOnRight : 0));
        button.onClick = [this, i] {
            context.appearance.setSelection (modes[i]);
            appearanceButtons[i].setToggleState (true, juce::dontSendNotification);
        };
        button.setToggleState (context.appearance.selection() == modes[i], juce::dontSendNotification);
        addAndMakeVisible (button);
    }

    // Audio
    addLabel (audioTitle, "audioTitle");
    addLabel (audioSystemLabel, "audioSystemLabel");
    addLabel (outputLabel, "outputLabel");
    addLabel (audioInfo, "audioInfo", true);
    audioSystemBox.setComponentID ("audioSystem");
    outputBox.setComponentID ("outputDevice");
    audioSystemBox.onChange = [this] {
        if (! updating && context.audioHost != nullptr)
            context.audioHost->setDeviceType (audioSystemBox.getText());
        refresh();
    };
    outputBox.onChange = [this] {
        if (! updating && context.audioHost != nullptr)
            context.audioHost->setOutputDevice (outputBox.getText());
        refresh();
    };

    // AI engine
    addLabel (engineTitle, "engineTitle");
    addLabel (workerStatus, "workerStatus", true);
    addLabel (backendLabel, "backendLabel");
    addLabel (deviceLabel, "deviceLabel");
    addLabel (deviceHelp, "deviceHelp", true);
    addLabel (modelsLabel, "modelsLabel");
    retryButton.setComponentID ("workerRetry");
    retryButton.onClick = [this] {
        if (context.app != nullptr)
            context.app->connectWorker();
    };
    backendBox.setComponentID ("workerBackend");
    deviceBox.setComponentID ("workerDevice");
    const auto chooseWorker = [this] {
        if (updating || context.app == nullptr)
            return;
        auto options = context.app->workerOptions();
        options.backend = static_cast<Backend> (backendBox.getSelectedId() - 1);
        options.device = static_cast<Device> (deviceBox.getSelectedId() - 1);
        if (! (options == context.app->workerOptions()))
            context.app->setWorkerOptions (options);
    };
    backendBox.onChange = chooseWorker;
    deviceBox.onChange = chooseWorker;
    modelsFolder.setComponentID ("modelsFolder");
    modelsFolder.onClick = [this] {
        if (context.app != nullptr)
            openFolder (context.app->paths().models());
    };

    // GPU support
    addLabel (gpuLabel, "gpuLabel");
    addLabel (gpuText, "gpuText", true);
    gpuText.setFont (Typography::font (TextStyle::subheadline));
    gpuText.setJustificationType (juce::Justification::topLeft);
    gpuText.setMinimumHorizontalScale (1.0f);
    gpuInstall.setComponentID ("gpuInstall");
    gpuCancel.setComponentID ("gpuCancel");
    gpuInstall.onClick = [this] { startGpuInstall(); };
    gpuCancel.onClick = [this] {
        if (context.gpu != nullptr)
            context.gpu->cancel();
    };
    addChildComponent (gpuInstall);
    addChildComponent (gpuCancel);
    if (context.gpu != nullptr)
        context.gpu->onChange = [this] { refresh(); };

    // Library
    addLabel (libraryTitle, "libraryTitle");
    addLabel (libraryLabel, "libraryLabel");
    libraryFolder.setComponentID ("libraryFolder");
    libraryFolder.onClick = [this] {
        if (context.app != nullptr)
            openFolder (context.app->paths().root());
    };
    workerLogButton.setComponentID ("workerLog");
    workerLogButton.onClick = [this] {
        if (context.app != nullptr)
            reveal (context.app->workerLog());
    };

    // Privacy
    addLabel (privacyTitle, "privacyTitle").setFont (Typography::font (TextStyle::headline));
    addLabel (privacyText, "privacyText", true).setFont (Typography::font (TextStyle::callout));
    privacyText.setJustificationType (juce::Justification::topLeft);
    deviceHelp.setFont (Typography::font (TextStyle::subheadline));
    deviceHelp.setJustificationType (juce::Justification::topLeft);
    audioInfo.setFont (Typography::font (TextStyle::subheadline));
    audioInfo.setJustificationType (juce::Justification::topLeft);
    for (auto* wrapped : { &privacyText, &deviceHelp, &audioInfo })
        wrapped->setMinimumHorizontalScale (1.0f); // wrap, never squeeze
    for (auto* title : { &audioTitle, &engineTitle, &libraryTitle })
        title->setFont (Typography::font (TextStyle::headline));

    for (auto* c : std::initializer_list<juce::Component*> { &audioSystemBox, &outputBox, &retryButton, &backendBox,
                                                              &deviceBox, &modelsFolder, &libraryFolder, &workerLogButton })
        addChildComponent (*c);

    localization.addListener (this);
    if (context.app != nullptr)
        context.app->addListener (this);
    if (context.audioHost != nullptr)
        context.audioHost->deviceManager().addChangeListener (this);
    relabel();
    lookAndFeelChanged();
    setSize (width, preferredHeight());
}

SettingsComponent::SettingsComponent (gc::persist::LanguageSettings& language, gc::persist::AppearanceSettings& appearance,
                                      gc::Localization& strings)
    : SettingsComponent (SettingsContext { language, appearance, nullptr, nullptr, {} }, strings)
{
}

SettingsComponent::~SettingsComponent()
{
    if (context.gpu != nullptr)
        context.gpu->onChange = nullptr;
    if (context.audioHost != nullptr)
        context.audioHost->deviceManager().removeChangeListener (this);
    if (context.app != nullptr)
        context.app->removeListener (this);
    localization.removeListener (this);
}

juce::String SettingsComponent::tr (const char* key) const { return localization.translate (juce::String::fromUTF8 (key)); }

juce::Label& SettingsComponent::addLabel (juce::Label& label, const juce::String& id, bool secondary)
{
    label.setComponentID (id);
    label.setBorderSize ({});
    label.setFont (Typography::font (TextStyle::body));
    label.getProperties().set ("secondary", secondary);
    addChildComponent (label);
    return label;
}

void SettingsComponent::openFolder (const juce::File& folder)
{
    if (context.open)
        context.open (folder);
    else
        folder.startAsProcess();
}

void SettingsComponent::reveal (const juce::File& file)
{
    if (context.reveal)
        context.reveal (file);
    else
        file.revealToUser();
}

void SettingsComponent::startGpuInstall()
{
    if (context.gpu == nullptr)
        return;
    auto proceed = [safe = juce::Component::SafePointer<SettingsComponent> (this)] {
        if (safe != nullptr && safe->context.gpu != nullptr)
            safe->context.gpu->install();
    };
    if (confirmGpuInstall)
    {
        confirmGpuInstall (std::move (proceed));
        return;
    }
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (tr ("Install GPU support?"))
                                      .withMessage (tr ("This downloads several GB from download.pytorch.org into the AI engine."))
                                      .withButton (tr ("Install"))
                                      .withButton (tr ("Cancel"))
                                      .withAssociatedComponent (this),
                                  [proceed] (int result) {
                                      if (result == 1)
                                          proceed();
                                  });
}

void SettingsComponent::refreshGpu()
{
    using Availability = app::GpuSupport::Availability;
    using State = app::GpuSupport::State;
    const auto availability = context.app != nullptr && context.gpu != nullptr ? context.gpu->availability()
                                                                               : Availability::notOffered;
    const auto state = context.gpu != nullptr ? context.gpu->state() : State::idle;
    const auto shown = availability != Availability::notOffered || state != State::idle;
    gpuLabel.setVisible (shown);
    gpuText.setVisible (shown);
    gpuLabel.setText (tr ("GPU support"), juce::dontSendNotification);
    gpuInstall.setButtonText (tr ("Install GPU Support…"));
    gpuCancel.setButtonText (tr ("Cancel"));
    gpuText.getProperties().set ("unavailable", state == State::failed);

    juce::String text;
    auto offerInstall = false;
    switch (state)
    {
        case State::installing:
            text = tr ("Installing GPU support… This downloads several GB and can take a while.");
            break;
        case State::succeeded:
            text = tr ("GPU support is installed. The AI engine restarts with it.");
            break;
        case State::failed:
            text = tr ("GPU support could not be installed: {1}").replace ("{1}", utf8 (context.gpu->message()));
            offerInstall = availability == Availability::offered;
            break;
        case State::cancelled:
        case State::idle:
            switch (availability)
            {
                case Availability::notOffered: break;
                case Availability::needsNvidiaDriver:
                    text = tr ("GPU support needs an NVIDIA graphics card with its driver installed.");
                    break;
                case Availability::offered:
                    text = tr ("Downloads the NVIDIA CUDA build of PyTorch (several GB) into the AI engine, so "
                               "separation can run on the graphics card.");
                    if (state == State::cancelled)
                        text = tr ("Installation cancelled.") + " " + text;
                    offerInstall = true;
                    break;
                case Availability::installed: text = tr ("GPU support is installed."); break;
            }
            break;
    }
    if (availability == Availability::installed && state != State::installing)
    {
        text = tr ("GPU support is installed.");
        offerInstall = false;
    }
    gpuText.setText (text, juce::dontSendNotification);
    gpuInstall.setVisible (shown && offerInstall);
    gpuCancel.setVisible (shown && state == State::installing);
}

void SettingsComponent::languageChanged() { relabel(); }
void SettingsComponent::appControllerChanged() { refresh(); }
void SettingsComponent::changeListenerCallback (juce::ChangeBroadcaster*) { refresh(); }

void SettingsComponent::relabel()
{
    languageLabel.setText (tr ("App language"), juce::dontSendNotification);
    appearanceLabel.setText (tr ("Appearance"), juce::dontSendNotification);
    appearanceButtons[0].setButtonText (tr ("System"));
    appearanceButtons[1].setButtonText (tr ("Light"));
    appearanceButtons[2].setButtonText (tr ("Dark"));

    audioTitle.setText (tr ("Audio"), juce::dontSendNotification);
    audioSystemLabel.setText (tr ("Audio system"), juce::dontSendNotification);
    outputLabel.setText (tr ("Output device"), juce::dontSendNotification);

    engineTitle.setText (tr ("AI Engine"), juce::dontSendNotification);
    retryButton.setButtonText (tr ("Retry"));
    backendLabel.setText (tr ("Engine"), juce::dontSendNotification);
    deviceLabel.setText (tr ("Processor"), juce::dontSendNotification);
    deviceHelp.setText (tr ("Choose CPU if separation fails on the graphics processor or runs out of its memory. "
                            "The CPU is slower but always works."),
                        juce::dontSendNotification);
    modelsLabel.setText (tr ("Models folder"), juce::dontSendNotification);

    // Combo boxes are announced by their row labels (SwiftUI Picker labels).
    for (auto [box, label] : { std::pair { &languageBox, &languageLabel }, std::pair { &audioSystemBox, &audioSystemLabel },
                               std::pair { &outputBox, &outputLabel }, std::pair { &backendBox, &backendLabel },
                               std::pair { &deviceBox, &deviceLabel } })
        box->setTitle (label->getText());

    libraryTitle.setText (tr ("Library"), juce::dontSendNotification);
    libraryLabel.setText (tr ("Library folder"), juce::dontSendNotification);
    workerLogButton.setButtonText (tr ("Show Worker Log"));

    privacyTitle.setText (tr ("Privacy"), juce::dontSendNotification);
    privacyText.setText (tr ("All audio processing happens on this computer. No analytics or telemetry are "
                             "collected. Network access is used for model downloads, web imports and optional "
                             "lyrics searches on LRCLIB."),
                         juce::dontSendNotification);
    refresh();
}

void SettingsComponent::refresh()
{
    const juce::ScopedValueSetter<bool> guard (updating, true);

    languageBox.clear (juce::dontSendNotification);
    languageBox.addItem (tr ("Automatic (system language)"), 1);
    languageBox.addItem (juce::String::fromUTF8 ("Ελληνικά"), 2); // names in their own language
    languageBox.addItem ("English", 3);
    for (int i = 0; i < (int) std::size (languages); ++i)
        if (languages[i] == context.language.selection())
            languageBox.setSelectedItemIndex (i, juce::dontSendNotification);

    // Audio
    const bool hasAudio = context.audioHost != nullptr;
    for (auto* c : std::initializer_list<juce::Component*> { &audioTitle, &outputLabel, &outputBox, &audioInfo })
        c->setVisible (hasAudio);
    bool severalTypes = false;
    if (hasAudio)
    {
        auto& manager = context.audioHost->deviceManager();
        const auto& types = manager.getAvailableDeviceTypes();
        severalTypes = types.size() > 1;
        audioSystemBox.clear (juce::dontSendNotification);
        for (int i = 0; i < types.size(); ++i)
        {
            audioSystemBox.addItem (types[i]->getTypeName(), i + 1);
            if (types[i]->getTypeName() == manager.getCurrentAudioDeviceType())
                audioSystemBox.setSelectedId (i + 1, juce::dontSendNotification);
        }
        const auto status = context.audioHost->status();
        outputBox.clear (juce::dontSendNotification);
        if (auto* type = manager.getCurrentDeviceTypeObject())
        {
            const auto names = type->getDeviceNames (false);
            for (int i = 0; i < names.size(); ++i)
            {
                outputBox.addItem (names[i], i + 1);
                if (names[i] == juce::String (status.outputDevice))
                    outputBox.setSelectedId (i + 1, juce::dontSendNotification);
            }
        }
        audioInfo.setText (status.isOpen ? tr ("{1} Hz · the guitar input, channel and buffer size are set in the Guitar window.")
                                               .replace ("{1}", juce::String (juce::roundToInt (status.sampleRate)))
                                         : tr ("No audio output device is open."),
                           juce::dontSendNotification);
    }
    audioSystemLabel.setVisible (hasAudio && severalTypes);
    audioSystemBox.setVisible (hasAudio && severalTypes);

    // AI engine and library
    const bool hasApp = context.app != nullptr;
    for (auto* c : std::initializer_list<juce::Component*> { &engineTitle, &workerStatus, &backendLabel, &backendBox,
                                                              &deviceLabel, &deviceBox, &deviceHelp, &modelsLabel,
                                                              &modelsFolder, &libraryTitle, &libraryLabel, &libraryFolder,
                                                              &workerLogButton })
        c->setVisible (hasApp);
    retryButton.setVisible (false);
    for (auto& row : modelRows)
    {
        removeChildComponent (row.name.get());
        removeChildComponent (row.state.get());
    }
    modelRows.clear();
    if (hasApp)
    {
        auto& app = *context.app;
        const auto& status = app.workerStatus();
        switch (status.state)
        {
            case app::WorkerStatus::State::connecting:
                workerStatus.setText (tr ("AI engine starting…"), juce::dontSendNotification);
                workerStatus.setTooltip ({});
                break;
            case app::WorkerStatus::State::ready:
                workerStatus.setText (tr ("AI engine ready · {1}").replace ("{1}", utf8 (status.info.device).toUpperCase()),
                                      juce::dontSendNotification);
                workerStatus.setTooltip ({});
                break;
            case app::WorkerStatus::State::unavailable:
                workerStatus.setText (tr ("AI engine unavailable"), juce::dontSendNotification);
                workerStatus.setTooltip (utf8 (status.message));
                retryButton.setVisible (true);
                break;
        }
        workerStatus.getProperties().set ("unavailable", status.state == app::WorkerStatus::State::unavailable);

        const auto options = app.workerOptions();
        const auto& devices = status.info.devices;
        backendBox.clear (juce::dontSendNotification);
        backendBox.addItem (tr ("Automatic"), (int) Backend::automatic + 1);
        if (mlxAvailable() || options.backend == Backend::mlx)
            backendBox.addItem (tr ("MLX (Apple Silicon)"), (int) Backend::mlx + 1);
        backendBox.addItem ("PyTorch", (int) Backend::torch + 1);
        backendBox.setSelectedId ((int) options.backend + 1, juce::dontSendNotification);

        deviceBox.clear (juce::dontSendNotification);
        deviceBox.addItem (tr ("Automatic"), (int) Device::automatic + 1);
        deviceBox.addItem ("CPU", (int) Device::cpu + 1);
        // CUDA when the worker reports it ("cuda:0"; never assumed per OS), or when it is the saved choice.
        const auto hasCuda = std::any_of (devices.begin(), devices.end(), [] (const std::string& d) { return d.rfind ("cuda", 0) == 0; });
        if (hasCuda || options.device == Device::cuda)
            deviceBox.addItem (tr ("NVIDIA GPU (CUDA)"), (int) Device::cuda + 1);
        deviceBox.setSelectedId ((int) options.device + 1, juce::dontSendNotification);

        modelsFolder.setButtonText (app.paths().models().getFullPathName());
        libraryFolder.setButtonText (app.paths().root().getFullPathName());

        for (const auto& model : app.models())
        {
            ModelRow row { std::make_unique<juce::Label>(), std::make_unique<juce::Label>() };
            addLabel (*row.name, juce::String ("model.") + utf8 (model.id)).setText (utf8 (model.displayName), juce::dontSendNotification);
            addLabel (*row.state, juce::String ("modelState.") + utf8 (model.id), true)
                .setText (model.isInstalled ? tr ("Installed") : tr ("Not downloaded"), juce::dontSendNotification);
            row.state->setJustificationType (juce::Justification::centredRight);
            row.name->setVisible (true);
            row.state->setVisible (true);
            modelRows.push_back (std::move (row));
        }
    }

    refreshGpu();
    for (auto* l : { &languageLabel, &appearanceLabel, &privacyTitle, &privacyText })
        l->setVisible (true);
    lookAndFeelChanged();
    if (getWidth() > 0 && getHeight() != preferredHeight())
        setSize (getWidth(), preferredHeight());
    else
        resized();
    repaint();
}

void SettingsComponent::lookAndFeelChanged()
{
    for (auto* child : getChildren())
        if (auto* label = dynamic_cast<juce::Label*> (child))
            label->setColour (juce::Label::textColourId,
                              (bool) label->getProperties()["unavailable"]
                                  ? unavailableOrange
                                  : Theme::colour (*this, (bool) label->getProperties()["secondary"] ? secondaryTextColourId
                                                                                                     : primaryTextColourId));
    for (auto* link : { &modelsFolder, &libraryFolder })
    {
        link->setColour (juce::HyperlinkButton::textColourId, Theme::colour (*this, inkColourId));
        link->setFont (Typography::font (TextStyle::callout), false, juce::Justification::centredRight);
    }
    repaint();
}

int SettingsComponent::wrappedLineCount (const juce::Label& label, int maxWidth)
{
    if (label.getText().isEmpty() || maxWidth <= 0)
        return 0;
    juce::AttributedString text;
    text.append (label.getText(), label.getFont());
    text.setWordWrap (juce::AttributedString::WordWrap::byWord);
    juce::TextLayout layout;
    layout.createLayout (text, (float) maxWidth);
    return layout.getNumLines();
}

int SettingsComponent::preferredHeight() const { return const_cast<SettingsComponent*> (this)->layout (false); }

void SettingsComponent::resized() { layout (true); }

int SettingsComponent::layout (bool apply)
{
    const auto place = [apply] (juce::Component& c, juce::Rectangle<int> r) {
        if (apply)
            c.setBounds (r);
    };
    const int w = std::max (getWidth(), width) - 2 * margin;
    const int x = margin;
    std::vector<juce::Rectangle<int>> boxes;
    int y = 22;

    const auto row = [&] (juce::Label& label, juce::Component& control, int controlW = controlWidth) {
        place (label, { x, y, labelWidth, rowHeight });
        place (control, { x + w - controlW, y + (rowHeight - 22) / 2, controlW, 22 });
        y += rowHeight;
    };
    const auto title = [&] (juce::Label& label) {
        place (label, { x - 12, y, w + 12, titleHeight - 6 });
        y += titleHeight;
    };
    const auto text = [&] (juce::Label& label, int minimumHeight) {
        // The height the wrapped text needs, plus a little air below it.
        const auto lines = juce::jmax (1, wrappedLineCount (label, w));
        const auto height = juce::jmax (minimumHeight, (int) std::ceil ((float) lines * label.getFont().getHeight()) + 8);
        place (label, { x, y, w, height });
        y += height;
    };
    const auto section = [&] (int top) { boxes.push_back ({ x - 12, top - 6, w + 24, y - top + 12 }); };

    // General
    {
        const int top = y;
        row (languageLabel, languageBox, 230);
        place (appearanceLabel, { x, y, labelWidth, rowHeight });
        auto segments = juce::Rectangle<int> (x + w - 230, y + (rowHeight - 22) / 2, 230, 22);
        const auto segmentWidth = segments.getWidth() / (int) appearanceButtons.size();
        for (auto& button : appearanceButtons)
            place (button, segments.removeFromLeft (segmentWidth));
        y += rowHeight;
        section (top);
        y += sectionGap;
    }

    if (context.audioHost != nullptr)
    {
        title (audioTitle);
        const int top = y;
        if (audioSystemBox.isVisible())
            row (audioSystemLabel, audioSystemBox);
        row (outputLabel, outputBox);
        text (audioInfo, 0);
        section (top);
        y += sectionGap;
    }

    if (context.app != nullptr)
    {
        title (engineTitle);
        const int top = y;
        place (workerStatus, { x, y, w - (retryButton.isVisible() ? 80 : 0), rowHeight });
        place (retryButton, { x + w - 70, y + (rowHeight - 22) / 2, 70, 22 });
        y += rowHeight;
        row (backendLabel, backendBox);
        row (deviceLabel, deviceBox);
        text (deviceHelp, 0);
        if (gpuLabel.isVisible())
        {
            auto* control = gpuCancel.isVisible() ? static_cast<juce::Component*> (&gpuCancel) : &gpuInstall;
            const auto& button = gpuCancel.isVisible() ? gpuCancel : gpuInstall;
            const auto buttonWidth = juce::GlyphArrangement::getStringWidthInt (
                                         getLookAndFeel().getTextButtonFont (const_cast<juce::TextButton&> (button), 22),
                                         button.getButtonText())
                                     + 32;
            row (gpuLabel, *control, juce::jlimit (90, controlWidth, buttonWidth));
            text (gpuText, 0);
        }
        row (modelsLabel, modelsFolder, w - labelWidth);
        for (auto& model : modelRows)
        {
            place (*model.name, { x, y, w - 140, 28 });
            place (*model.state, { x + w - 140, y, 140, 28 });
            y += 28;
        }
        section (top);
        y += sectionGap;

        title (libraryTitle);
        const int libraryTop = y;
        row (libraryLabel, libraryFolder, w - labelWidth);
        const auto logWidth = juce::GlyphArrangement::getStringWidthInt (getLookAndFeel().getTextButtonFont (workerLogButton, 22),
                                                                   workerLogButton.getButtonText()) + 32;
        place (workerLogButton, { x, y + (rowHeight - 22) / 2, juce::jlimit (80, w, logWidth), 22 });
        y += rowHeight;
        section (libraryTop);
        y += sectionGap;
    }

    {
        const int top = y;
        text (privacyTitle, 22);
        text (privacyText, 0);
        section (top);
    }
    if (apply)
        sections = boxes;
    return y + 22;
}

void SettingsComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::colour (*this, windowBackgroundColourId));
    // Grouped form sections.
    for (const auto& section : sections)
    {
        const auto box = section.toFloat();
        g.setColour (Theme::colour (*this, panelBackgroundColourId));
        g.fillRoundedRectangle (box, Theme::corner);
        g.setColour (Theme::colour (*this, separatorColourId));
        g.drawRoundedRectangle (box, Theme::corner, 1.0f);
    }
    g.setColour (Theme::colour (*this, separatorColourId));
    g.fillRect (margin, languageLabel.getBottom(), getWidth() - 2 * margin, 1);
}
} // namespace gc::gui
