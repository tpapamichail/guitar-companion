#include "gc/gui/Snapshot.h"

namespace gc::gui
{
juce::Image renderSnapshot (juce::Component& component, float scale)
{
    return component.createComponentSnapshot (component.getLocalBounds(), true, scale);
}

bool writePng (const juce::Image& image, const juce::File& file)
{
    if (! image.isValid() || ! file.getParentDirectory().createDirectory())
        return false;
    file.deleteFile();
    juce::FileOutputStream stream (file);
    if (! stream.openedOk())
        return false;
    juce::PNGImageFormat png;
    return png.writeImageToStream (image, stream);
}

juce::Array<juce::File> writeThemedSnapshots (juce::Component& component,
                                              ThemeController& theme,
                                              const juce::File& directory,
                                              const juce::String& name,
                                              float scale)
{
    const auto previous = theme.mode();
    juce::Array<juce::File> written;
    for (auto [mode, suffix] : { std::pair { AppearanceMode::light, "light" }, std::pair { AppearanceMode::dark, "dark" } })
    {
        theme.apply (mode);
        component.sendLookAndFeelChange();
        const auto file = directory.getChildFile (name + "-" + suffix + ".png");
        if (writePng (renderSnapshot (component, scale), file))
            written.add (file);
    }
    theme.apply (previous);
    component.sendLookAndFeelChange();
    return written;
}
} // namespace gc::gui
