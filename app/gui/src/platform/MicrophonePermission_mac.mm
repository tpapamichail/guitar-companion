#include "gc/gui/platform/MicrophonePermission.h"

#include <juce_events/juce_events.h>

#import <AVFoundation/AVFoundation.h>

namespace gc::gui::platform
{
MicrophoneAccessSystem systemMicrophoneAccess()
{
    return {
        [] {
            switch ([AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeAudio])
            {
                case AVAuthorizationStatusAuthorized: return MicrophoneAuthorization::authorized;
                case AVAuthorizationStatusNotDetermined: return MicrophoneAuthorization::notDetermined;
                case AVAuthorizationStatusDenied:
                case AVAuthorizationStatusRestricted:
                default: return MicrophoneAuthorization::denied;
            }
        },
        [] (std::function<void (bool)> answer) {
            auto shared = std::make_shared<std::function<void (bool)>> (std::move (answer));
            [AVCaptureDevice requestAccessForMediaType: AVMediaTypeAudio
                                     completionHandler: ^(BOOL granted) { (*shared) (granted == YES); }];
        },
        [] (std::function<void()> work) { juce::MessageManager::callAsync (std::move (work)); }
    };
}
} // namespace gc::gui::platform
