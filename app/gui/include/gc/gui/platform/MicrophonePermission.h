#pragma once

#include <functional>

namespace gc::gui::platform
{
/** What the OS says about microphone access for this app. */
enum class MicrophoneAuthorization
{
    authorized,
    notDetermined, ///< never asked: asking shows the system prompt
    denied         ///< denied or restricted: only System Settings can change it
};

/** The OS calls behind the permission request, replaceable in tests. */
struct MicrophoneAccessSystem
{
    std::function<MicrophoneAuthorization()> status;
    /** Shows the system prompt; answers on any thread. */
    std::function<void (std::function<void (bool granted)>)> request;
    /** Runs work on the message thread (juce::MessageManager::callAsync). */
    std::function<void (std::function<void()>)> post;
};

/** macOS: AVCaptureDevice authorization for audio (the prompt shows the
    bundle's NSMicrophoneUsageDescription). Other OSes: always authorized
    (desktop Windows/Linux have no per-app prompt for audio input). */
MicrophoneAccessSystem systemMicrophoneAccess();

/** The StudioController::Options::requestMicrophone hook: answers `done` with
    whether the app may record — at once when the OS already decided, otherwise
    on the message thread after the user answered the prompt (port of the
    Swift StudioModel.microphoneAccess). */
void requestMicrophoneAccess (std::function<void (bool granted)> done,
                              const MicrophoneAccessSystem& system = systemMicrophoneAccess());
} // namespace gc::gui::platform
