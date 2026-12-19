// Port of ArtworkTests.swift.
#include <catch2/catch_test_macros.hpp>

#include "gc/import/Artwork.h"

#include <juce_graphics/juce_graphics.h>

#include <optional>
#include <utility>
#include <vector>

using gc::Artwork;
using gc::ArtworkError;

namespace
{
/** A PNG made of three vertical bands: red | green | blue, split at `cuts`. */
std::vector<std::uint8_t> makeBandedImage (int width, int height, std::pair<int, int> cuts)
{
    juce::Image image (juce::Image::ARGB, width, height, true);
    {
        // Direct2D images (Windows) receive the drawing only when the
        // Graphics is destroyed, so it must end before the pixels are read.
        juce::Graphics g (image);
        g.setColour (juce::Colour (255, 0, 0));
        g.fillRect (0, 0, cuts.first, height);
        g.setColour (juce::Colour (0, 255, 0));
        g.fillRect (cuts.first, 0, cuts.second - cuts.first, height);
        g.setColour (juce::Colour (0, 0, 255));
        g.fillRect (cuts.second, 0, width - cuts.second, height);
    }

    juce::MemoryOutputStream out;
    juce::PNGImageFormat png;
    REQUIRE (png.writeImageToStream (image, out));
    const auto* bytes = static_cast<const std::uint8_t*> (out.getData());
    return { bytes, bytes + out.getDataSize() };
}

juce::Image decode (const std::vector<std::uint8_t>& data)
{
    auto image = juce::ImageFileFormat::loadFrom (data.data(), data.size());
    REQUIRE (image.isValid());
    return image;
}

bool isJpeg (const std::vector<std::uint8_t>& data)
{
    return data.size() > 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
}
} // namespace

TEST_CASE ("Artwork: wide image is cropped to its centre square", "[import][artwork]")
{
    // 1600×900: the centre square spans x 350…1250, exactly the green band.
    const auto wide = makeBandedImage (1600, 900, { 350, 1250 });
    const auto jpeg = Artwork::squareCrop (wide);
    CHECK (isJpeg (jpeg));
    const auto image = decode (jpeg);
    CHECK (image.getWidth() == 900);
    CHECK (image.getHeight() == 900);
    for (const auto& [x, y] : { std::pair { 3, 3 }, { 896, 3 }, { 3, 896 }, { 896, 896 }, { 450, 450 } })
    {
        const auto p = image.getPixelAt (x, y);
        INFO ("pixel " << x << "," << y << " = " << (int) p.getRed() << "," << (int) p.getGreen() << ","
                       << (int) p.getBlue());
        CHECK ((p.getGreen() > 200 && p.getRed() < 60 && p.getBlue() < 60));
    }
}

TEST_CASE ("Artwork: tall image is cropped too", "[import][artwork]")
{
    const auto image = decode (Artwork::squareCrop (makeBandedImage (400, 800, { 100, 300 })));
    CHECK (image.getWidth() == 400);
    CHECK (image.getHeight() == 400);
}

TEST_CASE ("Artwork: large images are scaled down", "[import][artwork]")
{
    const auto image = decode (Artwork::squareCrop (makeBandedImage (3000, 2000, { 500, 2500 }), 1000));
    CHECK (image.getWidth() == 1000);
    CHECK (image.getHeight() == 1000);
}

TEST_CASE ("Artwork: rejects data that is not an image", "[import][artwork]")
{
    const std::string text = "not an image";
    const std::vector<std::uint8_t> data (text.begin(), text.end());
    std::optional<ArtworkError::Kind> thrown;
    try
    {
        Artwork::squareCrop (data);
    }
    catch (const ArtworkError& e)
    {
        thrown = e.kind;
    }
    CHECK (thrown == ArtworkError::Kind::unreadableImage);
}

TEST_CASE ("Artwork: image extension follows the PNG magic", "[import][artwork]")
{
    CHECK (Artwork::imageExtension (makeBandedImage (4, 4, { 1, 2 })) == "png");
    CHECK (Artwork::imageExtension ({ 0xFF, 0xD8, 0xFF, 0xE0 }) == "jpg");
    CHECK (Artwork::imageExtension ({}) == "jpg");
}
