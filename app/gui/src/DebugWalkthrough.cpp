#include "gc/gui/DebugWalkthrough.h"

#include "gc/gui/Snapshot.h"

#include <iostream>

namespace gc::gui
{
DebugWalkthrough::DebugWalkthrough (app::AppController& controller, ThemeController& themeController,
                                    juce::Component& mainWindow, DebugFlags debugFlags, std::function<void()> quitApp)
    : app (controller), theme (themeController), window (mainWindow), flags (std::move (debugFlags)), quit (std::move (quitApp))
{
    started = juce::Time::getMillisecondCounterHiRes();
    buildSteps();
    startTimer (100);
}

DebugWalkthrough::~DebugWalkthrough() { stopTimer(); }

void DebugWalkthrough::report (const juce::String& text)
{
    std::cout << "[automation] " << text.toStdString() << std::endl;
}

void DebugWalkthrough::snapshot (const juce::String& name)
{
    if (flags.snapshotDir)
        writeThemedSnapshots (window, theme, *flags.snapshotDir, name);
}

void DebugWalkthrough::buildSteps()
{
    const auto always = [] { return true; };
    steps.push_back ({ always, [this] { snapshot ("0-empty"); }, 1500 });
    if (! flags.importAudio)
    {
        steps.push_back ({ always, [this] { quit(); }, 0 });
        return;
    }
    steps.push_back ({ [this] { return app.workerStatus().state != app::WorkerStatus::State::connecting; },
                       [this] {
                           const auto& status = app.workerStatus();
                           report ("worker: " + juce::String (status.state == app::WorkerStatus::State::ready
                                                                  ? "ready " + status.info.device
                                                                  : "unavailable " + status.message));
                           app.importFiles ({ *flags.importAudio });
                       },
                       0 });
    steps.push_back ({ [this] { return ! app.importInProgress() && app.selectedSong().has_value(); },
                       [this] {
                           snapshot ("1-imported");
                           const auto song = app.selectedSong();
                           report ("imported " + juce::String::fromUTF8 (song->title.c_str()) + " "
                                   + juce::String (song->durationSeconds, 2) + "s");
                           app.setEditingInfoID (song->id);
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("1b-edit-info");
                           app.setEditingInfoID (std::nullopt);
                           if (const auto song = app.selectedSong())
                               app.updateInfo (*song, "Funk Practice", "Test Band", "Loops");
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           const auto song = app.selectedSong();
                           report ("info: " + juce::String::fromUTF8 (song->title.c_str()) + " / "
                                   + juce::String::fromUTF8 (song->artist.c_str()) + " / "
                                   + juce::String::fromUTF8 (song->album.c_str()));
                           snapshot ("1c-renamed");
                           if (flags.mode)
                               if (const auto mode = parseSeparationMode (flags.mode->toStdString()))
                               {
                                   app.setMode (*mode);
                                   if (const auto tier = app.selection().defaultTier (*mode))
                                       app.setQuality (*tier);
                               }
                           if (flags.quality)
                               if (const auto tier = parseQualityTier (flags.quality->toStdString()))
                                   app.setQuality (*tier);
                       },
                       500 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("1d-setup");
                           if (const auto song = app.selectedSong())
                               app.startSeparation (*song);
                           if (! app.job())
                               report ("FAIL separation did not start");
                       },
                       500 });
    // While separating: one snapshot once the model runs.
    steps.push_back ({ [this] {
                          const auto& job = app.job();
                          if (job && ! capturedSeparating
                              && (job->stage == worker::SeparationStage::separating || job->fraction.value_or (0) > 0))
                          {
                              capturedSeparating = true;
                              snapshot ("2-separating");
                          }
                          return ! job.has_value();
                      },
                       [this] {
                           if (! capturedSeparating)
                               snapshot ("2-separating-missed");
                       },
                       0 });
    steps.push_back ({ always,
                       [this] {
                           const auto song = app.selectedSong();
                           if (! song || ! song->hasStems() || app.loadedSongID() != song->id)
                           {
                               report ("FAIL separation: "
                                       + juce::String::fromUTF8 (app.alert() ? app.alert()->message.c_str() : "no stems"));
                               snapshot ("FAIL");
                               quit();
                               return;
                           }
                           juce::StringArray stems;
                           for (const auto& [kind, file] : song->stems)
                               stems.add (juce::String (std::string (toString (kind))));
                           report ("stems: " + stems.joinIntoString (", ") + " model "
                                   + juce::String::fromUTF8 (song->separation ? song->separation->modelName.c_str() : "-"));
                           snapshot ("3-loaded");
                       },
                       800 });
    steps.push_back ({ always,
                       [this] {
                           app.setSidebarSelection (app::SidebarItem::statistics());
                       },
                       0 });
    steps.push_back ({ always,
                       [this] {
                           snapshot ("6-statistics");
                           report ("done");
                           quit();
                       },
                       600 });
}

void DebugWalkthrough::timerCallback()
{
    if (next >= steps.size())
    {
        stopTimer();
        return;
    }
    auto& step = steps[next];
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (readySince < 0)
    {
        if (! step.ready())
        {
            if (now - started > 30 * 60 * 1000.0)
            {
                report ("FAIL timed out at step " + juce::String (static_cast<int> (next)));
                quit();
            }
            return;
        }
        readySince = now;
    }
    if (now - readySince < step.delayMs)
        return;
    readySince = -1;
    ++next;
    step.action();
}
} // namespace gc::gui
