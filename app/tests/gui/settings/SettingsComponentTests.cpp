// The settings window's content (Swift SettingsView + the JUCE app's audio and
// AI engine choices) on an AppController with the fake worker and the manual
// test audio device.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

#include "app/AppControllerTestSupport.h"
#include "app/GpuTestSupport.h"
#include "gui/studio/StudioUiTestSupport.h"
#include "hosting/TestAudioDevice.h"

#include "gc/gui/GuitarCompanionApplication.h"
#include "gc/gui/settings/SettingsComponent.h"
#include "gc/gui/Snapshot.h"
#include "gc/gui/Theme.h"

using gc::test::child;
using gc::test::click;
using gc::test::findDescendant;

namespace
{
struct SettingsFixture : gc::test::AppFixture
{
    gc::persist::SettingsStore store { root.child ("settings.json") };
    gc::Localization strings;
    gc::persist::LanguageSettings language { store, strings, "en" };
    gc::persist::AppearanceSettings appearance { store, [] (auto) {} };
    gc::hosting::AudioHost host { engine, gc::test::manualDeviceTypes() };
    std::vector<juce::File> revealed, opened;

    SettingsFixture() { gc::gui::loadBundledTranslations (strings); }
    ~SettingsFixture() { host.close(); }

    std::unique_ptr<gc::gui::SettingsComponent> make (bool withApp, bool withHost)
    {
        gc::gui::SettingsContext context { language, appearance, nullptr, nullptr, {} };
        context.app = withApp ? &app() : nullptr;
        context.audioHost = withHost ? &host : nullptr;
        context.reveal = [this] (const juce::File& f) { revealed.push_back (f); };
        context.open = [this] (const juce::File& f) { opened.push_back (f); };
        auto component = std::make_unique<gc::gui::SettingsComponent> (context, strings);
        component->setSize (520, component->preferredHeight());
        return component;
    }
};
} // namespace

TEST_CASE ("Settings: without the app only the general and privacy sections show", "[gui][settings]")
{
    SettingsFixture f;
    auto settings = f.make (false, false);
    CHECK (findDescendant (*settings, "language") != nullptr);
    CHECK (findDescendant (*settings, "privacyText") != nullptr);
    CHECK_FALSE (child<juce::ComboBox> (*settings, "workerBackend").isVisible());
    CHECK_FALSE (child<juce::ComboBox> (*settings, "outputDevice").isVisible());
    CHECK (settings->preferredHeight() < 400);
}

TEST_CASE ("Settings: the AI engine shows its status, the models and the engine choice", "[gui][settings]")
{
    SettingsFixture f;
    auto settings = f.make (true, false);
    CHECK (child<juce::Label> (*settings, "engineTitle").getText() == "AI Engine");
    CHECK (child<juce::Label> (*settings, "workerStatus").getText() == juce::String::fromUTF8 ("AI engine ready \xc2\xb7 CPU"));
    CHECK_FALSE (child<juce::Button> (*settings, "workerRetry").isVisible());

    auto& backend = child<juce::ComboBox> (*settings, "workerBackend");
    CHECK (backend.isVisible());
    CHECK (backend.getText() == "Automatic");
    CHECK (backend.getItemText (backend.getNumItems() - 1) == "PyTorch");
    backend.setSelectedItemIndex (backend.getNumItems() - 1, juce::sendNotificationSync);
    CHECK (f.app().workerOptions().backend == gc::worker::WorkerBackend::torch);

    auto& device = child<juce::ComboBox> (*settings, "workerDevice");
    CHECK (device.getText() == "Automatic");
    CHECK (device.getItemText (1) == "CPU");
    device.setSelectedItemIndex (1, juce::sendNotificationSync); // "use CPU"
    CHECK (f.app().workerOptions().device == gc::worker::WorkerDevice::cpu);
    f.executor.drain();

    CHECK (child<juce::Label> (*settings, "model.vocals-balanced").getText() == "Model vocals-balanced");
    CHECK (child<juce::Label> (*settings, "modelState.vocals-balanced").getText() == "Installed");
    f.worker->catalog[2].isInstalled = false;
    f.app().connectWorker();
    f.executor.drain();
    CHECK (child<juce::Label> (*settings, "modelState.band6-max").getText() == "Not downloaded");

    auto& models = child<juce::HyperlinkButton> (*settings, "modelsFolder");
    CHECK (models.getButtonText() == f.paths.models().getFullPathName());
    click (models);
    auto& library = child<juce::HyperlinkButton> (*settings, "libraryFolder");
    CHECK (library.getButtonText() == f.paths.root().getFullPathName());
    click (library);
    click (child<juce::Button> (*settings, "workerLog"));
    // Swift: NSWorkspace.open on the folders, revealWorkerLog() for the log.
    REQUIRE (f.opened.size() == 2);
    CHECK (f.opened[0] == f.paths.models());
    CHECK (f.opened[1] == f.paths.root());
    REQUIRE (f.revealed.size() == 1);
    CHECK (f.revealed[0] == f.app().workerLog());
}

TEST_CASE ("Settings: an unavailable engine offers a retry", "[gui][settings]")
{
    SettingsFixture f;
    f.worker->helloError = gc::worker::WorkerClientError::launchFailed ("no python");
    f.app().connectWorker();
    f.executor.drain();
    REQUIRE (f.app().workerStatus().state == gc::app::WorkerStatus::State::unavailable);
    auto settings = f.make (true, false);
    CHECK (child<juce::Label> (*settings, "workerStatus").getText() == "AI engine unavailable");
    auto& retry = child<juce::Button> (*settings, "workerRetry");
    CHECK (retry.isVisible());
    f.worker->helloError.reset();
    click (retry);
    f.executor.drain();
    CHECK (child<juce::Label> (*settings, "workerStatus").getText() == juce::String::fromUTF8 ("AI engine ready \xc2\xb7 CPU"));
    CHECK_FALSE (retry.isVisible());
}

TEST_CASE ("Settings: the audio section chooses the output device", "[gui][settings]")
{
    SettingsFixture f;
    REQUIRE (f.host.open().isEmpty());
    auto settings = f.make (true, true);
    auto& output = child<juce::ComboBox> (*settings, "outputDevice");
    CHECK (output.isVisible());
    REQUIRE (output.getNumItems() == 1);
    CHECK (output.getText() == "GC Test Output");
    CHECK_FALSE (child<juce::ComboBox> (*settings, "audioSystem").isVisible()); // one device type only
    CHECK (child<juce::Label> (*settings, "audioInfo").getText().contains ("48000 Hz"));
}

TEST_CASE ("Settings: the sections follow the app language", "[gui][settings]")
{
    SettingsFixture f;
    auto settings = f.make (true, true);
    f.language.setSelection (gc::persist::LanguageSettings::Language::greek);
    CHECK (child<juce::Label> (*settings, "engineTitle").getText() == juce::String::fromUTF8 ("Μηχανή AI"));
    CHECK (child<juce::Label> (*settings, "libraryTitle").getText() == juce::String::fromUTF8 ("Βιβλιοθήκη"));
}

TEST_CASE ("Settings: long texts wrap instead of being squeezed", "[gui][settings]")
{
    using Language = gc::persist::LanguageSettings::Language;
    const auto language = GENERATE (Language::english, Language::greek);
    SettingsFixture f;
    f.language.setSelection (language);
    auto settings = f.make (true, true);

    // Measured with the font each view really draws in (the UI typeface with its tracking).
    const auto textWidth = [] (const juce::String& text, const juce::Font& font) {
        return juce::GlyphArrangement::getStringWidthInt (font, text);
    };
    for (const auto* id : { "deviceHelp", "audioInfo", "privacyText" })
    {
        INFO (id);
        auto& label = child<juce::Label> (*settings, id);
        CHECK (label.getMinimumHorizontalScale() == 1.0f);
        const auto lines = (textWidth (label.getText(), label.getFont()) + label.getWidth() - 1) / label.getWidth();
        CHECK (label.getHeight() >= (int) std::ceil ((float) lines * label.getFont().getHeight()));
    }

    // The button fits its text in the look and feel's button font, with margins.
    auto& log = child<juce::TextButton> (*settings, "workerLog");
    CHECK (log.getWidth() >= textWidth (log.getButtonText(), log.getLookAndFeel().getTextButtonFont (log, log.getHeight())) + 24);
}

TEST_CASE ("Settings: the worker's CUDA device (cuda:0) is offered as the NVIDIA GPU", "[gui][settings]")
{
    SettingsFixture f;
    f.worker->devices = { "cuda:0", "cpu" };
    f.app().connectWorker();
    f.executor.drain();
    auto settings = f.make (true, false);
    auto& device = child<juce::ComboBox> (*settings, "workerDevice");
    REQUIRE (device.getNumItems() == 3);
    CHECK (device.getItemText (2) == "NVIDIA GPU (CUDA)");
}

namespace
{
struct GpuSettingsFixture : SettingsFixture
{
    gc::test::PackagedRuntime runtime { gc::AppPaths::Platform::linuxOS };
    bool driver = true;
    int runs = 0;
    std::unique_ptr<gc::app::GpuSupport> gpu;

    GpuSettingsFixture()
    {
        gc::app::GpuSupport::Options options;
        options.context = runtime.context();
        options.nvidiaDriver = [this] { return driver; };
        options.runner = [this] (const gc::process::ProcessSpec&, const gc::process::CancelToken&) {
            ++runs;
            return gc::process::ProcessResult {};
        };
        gpu = std::make_unique<gc::app::GpuSupport> (app(), executor, std::move (options));
    }

    std::unique_ptr<gc::gui::SettingsComponent> makeWithGpu()
    {
        gc::gui::SettingsContext context { language, appearance, &app(), nullptr, {} };
        context.gpu = gpu.get();
        auto component = std::make_unique<gc::gui::SettingsComponent> (context, strings);
        component->confirmGpuInstall = [] (std::function<void()> proceed) { proceed(); };
        component->setSize (520, component->preferredHeight());
        return component;
    }
};
} // namespace

TEST_CASE ("Settings: Install GPU support runs the installer and shows its progress and result", "[gui][settings][gpu]")
{
    GpuSettingsFixture f;
    auto settings = f.makeWithGpu();
    auto& title = child<juce::Label> (*settings, "gpuLabel");
    auto& install = child<juce::Button> (*settings, "gpuInstall");
    auto& text = child<juce::Label> (*settings, "gpuText");
    auto& cancel = child<juce::Button> (*settings, "gpuCancel");
    CHECK (title.isVisible());
    CHECK (title.getText() == "GPU support");
    CHECK (install.isVisible());
    CHECK (install.getButtonText() == juce::String::fromUTF8 ("Install GPU Support…"));
    CHECK (text.getText().contains ("several GB"));
    CHECK_FALSE (cancel.isVisible());
    CHECK (install.getBottom() <= text.getY() + text.getHeight()); // laid out inside the section
    const auto before = settings->preferredHeight();

    click (install);
    CHECK (f.gpu->state() == gc::app::GpuSupport::State::installing);
    CHECK (text.getText().startsWith (juce::String::fromUTF8 ("Installing GPU support…")));
    CHECK (cancel.isVisible());
    CHECK_FALSE (install.isVisible());

    f.executor.drain();
    CHECK (f.runs == 1);
    CHECK (f.gpu->state() == gc::app::GpuSupport::State::succeeded);
    CHECK (text.getText() == "GPU support is installed. The AI engine restarts with it.");
    CHECK_FALSE (cancel.isVisible());
    CHECK (settings->preferredHeight() >= before - 40);
}

TEST_CASE ("Settings: without an NVIDIA driver GPU support is explained, not offered; macOS hides it", "[gui][settings][gpu]")
{
    GpuSettingsFixture f;
    f.driver = false;
    auto settings = f.makeWithGpu();
    CHECK (child<juce::Label> (*settings, "gpuLabel").isVisible());
    CHECK_FALSE (child<juce::Button> (*settings, "gpuInstall").isVisible());
    CHECK (child<juce::Label> (*settings, "gpuText").getText().contains ("NVIDIA"));

    auto plain = f.make (true, false); // no installer (macOS, development builds)
    CHECK_FALSE (child<juce::Label> (*plain, "gpuLabel").isVisible());
    CHECK_FALSE (child<juce::Button> (*plain, "gpuInstall").isVisible());
}

TEST_CASE ("Settings snapshots: GPU support offered and installing (en/el, light/dark)", "[.][snapshot-gpu]")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GC_SNAPSHOT_DIR", {});
    if (dir.isEmpty())
        return;
    for (auto* language : { "en", "el" })
    {
        GpuSettingsFixture f;
        f.strings.setLanguage (language);
        gc::gui::ThemeController theme;
        auto settings = f.makeWithGpu();
        gc::gui::writeThemedSnapshots (*settings, theme, juce::File (dir), juce::String ("settings-gpu-") + language);
        click (child<juce::Button> (*settings, "gpuInstall"));
        settings->setSize (520, settings->preferredHeight());
        gc::gui::writeThemedSnapshots (*settings, theme, juce::File (dir), juce::String ("settings-gpu-installing-") + language);
        f.gpu->cancel();
        f.executor.drain();
    }
}
