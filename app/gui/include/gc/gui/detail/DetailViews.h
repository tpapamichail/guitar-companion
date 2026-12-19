#pragma once

#include "gc/app/AppController.h"
#include "gc/gui/ArtworkComponent.h"
#include "gc/gui/detail/ViewSlots.h"
#include "gc/gui/library/Dialogs.h"
#include "gc/gui/library/LibraryViews.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

/* The song detail column of Views/SongDetailView.swift: header, separation
   setup and progress, export menu and the song info sheet. */
namespace gc::gui
{
// MARK: Separation setup

/** "Installed" / the first-use download note of a model (Swift `modelNote`). */
juce::String modelNote (const worker::SeparationModel& model);

/** The AI engine choice: backend and device, including "use the CPU". Saves
    through `AppController::setWorkerOptions`, which restarts the worker. */
class EngineChoice final : public juce::Component, private app::AppController::Listener, private gc::Localization::Listener
{
public:
    explicit EngineChoice (app::AppController& controller);
    ~EngineChoice() override;

    juce::ComboBox& backendBox() { return backend; }
    juce::ComboBox& deviceBox() { return device; }

    void resized() override;
    void lookAndFeelChanged() override;

private:
    void appControllerChanged() override { update(); }
    void languageChanged() override;
    void relabel();
    void update();
    void choose();

    app::AppController& app;
    juce::Label title;
    juce::ComboBox backend, device;
};

/** Goals, advanced settings (stems, quality, engine) and the Separate button
    (Swift `SeparationSetupView`). Without a ready worker it shows the worker
    status and the engine choice, so the user can switch to the CPU. Sets its
    own height for its width. */
class SeparationSetup final : public juce::Component, private app::AppController::Listener, private gc::Localization::Listener
{
public:
    SeparationSetup (app::AppController& controller, Uuid songID, std::function<void()> onCancel = {});
    ~SeparationSetup() override;

    bool canSeparate() const;
    /** The reason shown under the button ("Another song is being separated." …), or empty. */
    juce::String blockedReason() const;
    bool isAdvancedOpen() const { return advancedOpen; }
    void setAdvancedOpen (bool open);
    /** Lays out for `width` and returns the height needed. */
    int layoutFor (int width);

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    class GoalButton;
    void appControllerChanged() override { update(); }
    void languageChanged() override;
    void relabel();
    void update();

    app::AppController& app;
    Uuid song;
    std::function<void()> onCancel;
    bool advancedOpen = false;
    bool ready = false;
    juce::Label title, modeLabel, qualityLabel, modelName, modelStems, studioNote, note, presetName, blocked, privacy;
    std::vector<std::unique_ptr<GoalButton>> goals;
    practice::IconButton advanced { "setup.advanced", {} };
    practice::IconButton separate { "setup.separate", practice::glyphs::wand };
    juce::TextButton cancel;
    juce::ComboBox mode;
    std::vector<std::unique_ptr<juce::TextButton>> tiers;
    std::vector<std::unique_ptr<juce::Label>> unavailable;
    WorkerStatusBadge status;
    EngineChoice engine;
};

// MARK: Separation progress

/** The texts of the progress view for a job (Swift `SeparationProgressView`). */
struct SeparationProgressText
{
    juce::String stage;
    /** "42%" while downloading, or the GPU preparation note; empty otherwise. */
    juce::String download;
    juce::String elapsed;
    /** "· about 1:05 left" when the estimate is reliable, else empty. */
    juce::String remaining;
};

SeparationProgressText separationProgressText (const app::SeparationJobState& job, double elapsedSeconds,
                                               const std::string& device);

/** Stage, progress bar, elapsed time and estimate, and Cancel. */
class SeparationProgress final : public juce::Component,
                                 private juce::Timer,
                                 private app::AppController::Listener,
                                 private gc::Localization::Listener
{
public:
    static constexpr int preferredHeight = 186;

    explicit SeparationProgress (app::AppController& controller);
    ~SeparationProgress() override;

    juce::String stageText() const { return stage.getText(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void timerCallback() override { update(); }
    void appControllerChanged() override { update(); }
    void languageChanged() override;
    void update();

    app::AppController& app;
    juce::Label title, modelName, stage, timing;
    double progress = -1.0;
    juce::ProgressBar bar { progress };
    juce::TextButton cancel;
};

// MARK: Export

/** Export menu item ids: `exportPracticeToggle`, and per format f (0 wav,
    1 flac, 2 mp3) `exportItemId (f, item)`. */
namespace ExportItems
{
    inline constexpr int practiceToggle = 1;
    inline constexpr int vocalsOnly = 1;
    inline constexpr int withoutVocals = 2;
    inline constexpr int currentMix = 3;
    inline constexpr int allStems = 4;
    inline constexpr int stemBase = 10; ///< + index in allStemKinds
    constexpr int id (int format, int item) { return 100 * (format + 1) + item; }
} // namespace ExportItems

/** The Export button and its menu (Swift `ExportMenu`). */
class ExportMenu final : public juce::Component, private app::AppController::Listener, private gc::Localization::Listener
{
public:
    ExportMenu (app::AppController& controller, Dialogs& dialogs, Uuid songID);
    ~ExportMenu() override;

    juce::PopupMenu menu() const;
    void perform (int menuResult);
    juce::Button& button() { return exportButton; }

    void resized() override;

private:
    void appControllerChanged() override;
    void languageChanged() override;

    app::AppController& app;
    Dialogs& dialogs;
    Uuid song;
    practice::IconButton exportButton { "detail.exportButton", practice::glyphs::share };
};

// MARK: Song info

/** Title, artist and album of a song (Swift `SongInfoSheet`). Save is disabled
    for an empty title; both buttons end editing (`setEditingInfoID (nullopt)`). */
class SongInfoDialog final : public juce::Component, private gc::Localization::Listener
{
public:
    SongInfoDialog (app::AppController& controller, const Song& song);
    ~SongInfoDialog() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void languageChanged() override;
    void relabel();
    void update();

    app::AppController& app;
    Song song;
    juce::Label title, titleLabel, artistLabel, albumLabel, path;
    juce::TextEditor titleField, artistField, albumField;
    juce::TextButton cancel, save;
};

// MARK: Song detail

/** One song (Swift `SongDetailView`): the header (artwork, title, favourite,
    export, options, focus mode) and, below it, the separation setup or
    progress, or — for a loaded song with stems — the practice slots
    (practice with its display, mixer, takes; see ViewSlots). Scrolls vertically;
    the content is at most 930 px wide (1250 in focus mode). */
class SongDetail final : public juce::Component, private app::AppController::Listener, private gc::Localization::Listener
{
public:
    enum class Body
    {
        none,
        setup,
        progress,
        practice
    };

    SongDetail (app::AppController& controller, Dialogs& dialogs, const ViewSlots& slots, Uuid songID);
    ~SongDetail() override;

    const Uuid& songID() const { return song; }
    Body body() const { return currentBody; }
    bool isReseparating() const { return reseparating; }
    void setReseparating (bool on);

    /** The song options menu (Edit Info…, Separate Again…, sample rate, model). */
    juce::PopupMenu optionsMenu() const;
    void performOption (int menuResult);

    /** The mounted slot (or placeholder) named "practice", "mixer" or "takes". */
    juce::Component* slot (const juce::String& name) const;
    juce::Viewport& viewport() { return scroller; }

    void resized() override;
    void lookAndFeelChanged() override;

private:
    class Content;
    void appControllerChanged() override;
    void languageChanged() override;
    void relabel();
    void update();
    void rebuildBody();
    void layoutContent();

    app::AppController& app;
    Dialogs& dialogs;
    const ViewSlots& slots;
    Uuid song;
    Body currentBody = Body::none;
    bool reseparating = false;
    std::optional<Uuid> lastJobSong;
    juce::Viewport scroller;
    std::unique_ptr<Content> content;
};
} // namespace gc::gui
