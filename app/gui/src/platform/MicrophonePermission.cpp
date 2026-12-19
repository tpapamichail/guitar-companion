#include "gc/gui/platform/MicrophonePermission.h"

#include <juce_events/juce_events.h>

namespace gc::gui::platform
{
#if ! JUCE_MAC
MicrophoneAccessSystem systemMicrophoneAccess()
{
    return { [] { return MicrophoneAuthorization::authorized; },
             [] (std::function<void (bool)> answer) { answer (true); },
             [] (std::function<void()> work) { juce::MessageManager::callAsync (std::move (work)); } };
}
#endif

void requestMicrophoneAccess (std::function<void (bool)> done, const MicrophoneAccessSystem& system)
{
    switch (system.status())
    {
        case MicrophoneAuthorization::authorized: done (true); return;
        case MicrophoneAuthorization::denied: done (false); return;
        case MicrophoneAuthorization::notDetermined: break;
    }
    system.request ([post = system.post, answer = std::move (done)] (bool granted) mutable {
        post ([reply = std::move (answer), granted] { reply (granted); });
    });
}
} // namespace gc::gui::platform
