#include "gc/gui/library/Dialogs.h"

namespace gc::gui
{
NativeDialogs::NativeDialogs (std::vector<std::string> audioExtensions) : extensions (std::move (audioExtensions)) {}

NativeDialogs::~NativeDialogs() = default;

void NativeDialogs::chooseAudioFiles (std::function<void (std::vector<juce::File>)> done)
{
    juce::StringArray patterns;
    for (const auto& extension : extensions)
        patterns.add ("*." + juce::String (extension));
    chooser = std::make_unique<juce::FileChooser> (juce::String(), juce::File(), patterns.joinIntoString (";"));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [callback = std::move (done), weak = std::weak_ptr<int> (alive)] (const juce::FileChooser& fc) {
                              if (weak.expired() || fc.getResults().isEmpty())
                                  return;
                              std::vector<juce::File> files;
                              for (const auto& file : fc.getResults())
                                  files.push_back (file);
                              callback (std::move (files));
                          });
}

void NativeDialogs::chooseSaveFile (const juce::String& suggestedName, std::function<void (juce::File)> done)
{
    const auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    chooser = std::make_unique<juce::FileChooser> (juce::String(), folder.getChildFile (suggestedName),
                                                   "*" + juce::File (suggestedName).getFileExtension());
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [callback = std::move (done), weak = std::weak_ptr<int> (alive)] (const juce::FileChooser& fc) {
                              if (! weak.expired() && fc.getResult() != juce::File())
                                  callback (fc.getResult());
                          });
}

void NativeDialogs::chooseFolder (const juce::String& prompt, std::function<void (juce::File)> done)
{
    chooser = std::make_unique<juce::FileChooser> (prompt, juce::File::getSpecialLocation (juce::File::userMusicDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [callback = std::move (done), weak = std::weak_ptr<int> (alive)] (const juce::FileChooser& fc) {
                              if (! weak.expired() && fc.getResult().isDirectory())
                                  callback (fc.getResult());
                          });
}

void NativeDialogs::ask (const juce::String& title, const juce::String& message, const juce::StringArray& buttons,
                         std::function<void (int)> done)
{
    // AlertWindow returns the button's result code; 0 is Escape. Codes are
    // index + 1, and Escape maps to the last (cancel) button.
    auto* window = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon);
    for (int i = 0; i < buttons.size(); ++i)
        window->addButton (buttons[i], i + 1,
                           i == 0 ? juce::KeyPress (juce::KeyPress::returnKey) : juce::KeyPress(),
                           i == buttons.size() - 1 ? juce::KeyPress (juce::KeyPress::escapeKey) : juce::KeyPress());
    const auto count = buttons.size();
    window->enterModalState (true,
                             juce::ModalCallbackFunction::create (
                                 [callback = std::move (done), count, weak = std::weak_ptr<int> (alive)] (int result) {
                                     if (! weak.expired() && callback)
                                         callback (result == 0 ? count - 1 : result - 1);
                                 }),
                             true);
}
} // namespace gc::gui
