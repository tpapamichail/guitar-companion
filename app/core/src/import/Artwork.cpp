// The only gc_core file allowed to use juce_graphics (image codecs; plan §1.2).
#include "gc/import/Artwork.h"

#include <juce_graphics/juce_graphics.h>

#include <algorithm>

namespace gc
{
std::vector<std::uint8_t> Artwork::squareCrop (const std::vector<std::uint8_t>& data, int maxSide)
{
    const auto image = data.empty() ? juce::Image() : juce::ImageFileFormat::loadFrom (data.data(), data.size());
    if (! image.isValid())
        throw ArtworkError (ArtworkError::Kind::unreadableImage);

    const auto side = std::min (image.getWidth(), image.getHeight());
    if (side <= 0)
        throw ArtworkError (ArtworkError::Kind::unreadableImage);
    const auto square = image.getClippedImage ({ (image.getWidth() - side) / 2, (image.getHeight() - side) / 2, side, side });

    const auto output = std::min (side, std::max (1, maxSide));
    auto scaled = output == side ? square.createCopy()
                                 : square.rescaled (output, output, juce::Graphics::highResamplingQuality);
    // JPEG has no alpha; like the Swift app's noneSkipLast context, drop it.
    scaled = scaled.convertedToFormat (juce::Image::RGB);

    juce::MemoryOutputStream out;
    juce::JPEGImageFormat jpeg;
    jpeg.setQuality (0.9f);
    if (! jpeg.writeImageToStream (scaled, out) || out.getDataSize() == 0)
        throw ArtworkError (ArtworkError::Kind::encodingFailed);
    const auto* bytes = static_cast<const std::uint8_t*> (out.getData());
    return { bytes, bytes + out.getDataSize() };
}

std::string Artwork::imageExtension (const std::vector<std::uint8_t>& data)
{
    const bool png = data.size() >= 4 && data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47;
    return png ? "png" : "jpg";
}
} // namespace gc
