#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace gc::gui
{
/** File panels and message boxes, behind an interface so views can be tested
    without opening native windows. Every callback runs on the message thread;
    a cancelled panel does not call back. */
class Dialogs
{
public:
    virtual ~Dialogs() = default;

    /** Open panel for audio files (several at once). */
    virtual void chooseAudioFiles (std::function<void (std::vector<juce::File>)> done) = 0;
    /** Save panel with a suggested file name. */
    virtual void chooseSaveFile (const juce::String& suggestedName, std::function<void (juce::File)> done) = 0;
    /** Folder panel; `prompt` is the confirm button / title (e.g. "Export Here"). */
    virtual void chooseFolder (const juce::String& prompt, std::function<void (juce::File)> done) = 0;
    /** A message box. The last button cancels (also on Escape); `done` gets
        the index of the button pressed. */
    virtual void ask (const juce::String& title, const juce::String& message, const juce::StringArray& buttons,
                      std::function<void (int)> done) = 0;
};

/** juce::FileChooser and juce::AlertWindow, both asynchronous. */
class NativeDialogs final : public Dialogs
{
public:
    explicit NativeDialogs (std::vector<std::string> audioExtensions);
    ~NativeDialogs() override;

    void chooseAudioFiles (std::function<void (std::vector<juce::File>)> done) override;
    void chooseSaveFile (const juce::String& suggestedName, std::function<void (juce::File)> done) override;
    void chooseFolder (const juce::String& prompt, std::function<void (juce::File)> done) override;
    void ask (const juce::String& title, const juce::String& message, const juce::StringArray& buttons,
              std::function<void (int)> done) override;

private:
    std::vector<std::string> extensions;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<int> alive = std::make_shared<int> (0);
};
} // namespace gc::gui
