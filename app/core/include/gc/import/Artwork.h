#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace gc
{
class ArtworkError : public std::runtime_error
{
public:
    enum class Kind
    {
        unreadableImage,
        encodingFailed
    };

    explicit ArtworkError (Kind k)
        : std::runtime_error (k == Kind::unreadableImage ? "unreadable image" : "image encoding failed"), kind (k)
    {
    }

    Kind kind;
};

/** Turns a picture (e.g. a 16:9 video thumbnail) into square cover art. */
class Artwork
{
public:
    /** Crops the centre square, scales it down to at most `maxSide` pixels and
        returns it as JPEG (quality 0.9). @throws ArtworkError */
    static std::vector<std::uint8_t> squareCrop (const std::vector<std::uint8_t>& data, int maxSide = 1000);

    /** "png" when the data starts with the PNG magic 89 50 4E 47, else "jpg"
        (the import rule for embedded artwork, plan §4.3). */
    static std::string imageExtension (const std::vector<std::uint8_t>& data);
};
} // namespace gc
