#include "gc/analysis/Chromagram.h"

#include "gc/analysis/SpectralFrames.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gc
{
namespace
{
struct Peak
{
    double midi;
    float level;
};
} // namespace

Chromagram::Chromagram (std::span<const float> signal, double sampleRate)
{
    // ~0.19 s window for semitone resolution down to the low E string.
    const int frameSize = 1 << static_cast<int> (std::round (std::log2 (sampleRate * 0.186)));
    const SpectralFrames spectral (frameSize, frameSize / 2, sampleRate);
    const double binHz = spectral.frequency (1);
    const int first = std::max (1, static_cast<int> (35 / binHz));
    const int upperBound = std::min (spectral.binCount() - 1, static_cast<int> (2100 / binHz) + 1);
    const int last = std::max (first, upperBound); // exclusive
    std::vector<std::vector<Peak>> peaks;
    double x = 0, y = 0, weight = 0;
    spectral.forEachFrame (signal, [&] (int index, std::span<const float> magnitudes)
                           {
                               std::vector<Peak> frame;
                               float loudest = 0;
                               for (int b = first; b < last; ++b)
                                   loudest = std::max (loudest, magnitudes[static_cast<size_t> (b)]);
                               const float floor = loudest * 0.03f;
                               for (int b = first; b < last; ++b)
                               {
                                   const auto bin = static_cast<size_t> (b);
                                   const float left = magnitudes[bin - 1], centre = magnitudes[bin], right = magnitudes[bin + 1];
                                   if (! (centre > floor && centre > left && centre >= right))
                                       continue;
                                   // Interpolate a Hann peak before rounding to semitones. At low E
                                   // a single FFT bin spans roughly a whole semitone.
                                   const float offset = 2 * (right - left) / (left + 2 * centre + right);
                                   const double frequency = (static_cast<double> (b) + static_cast<double> (offset)) * binHz;
                                   const double midi = 69 + 12 * std::log2 (frequency / 440);
                                   // Reduce fifths and major thirds contributed by a lower note's
                                   // third and fifth partials. Keep any excess from a played note.
                                   float level = centre;
                                   for (int partial : { 3, 5 })
                                   {
                                       if (! (frequency / partial >= 55))
                                           continue;
                                       const auto lower = static_cast<size_t> (std::round (frequency / partial / binHz));
                                       level -= magnitudes[lower] * 1.3f / static_cast<float> (partial);
                                   }
                                   if (! (level > floor))
                                       continue;
                                   frame.push_back ({ midi, level });
                                   // Fractional MIDI pitches wrap at half a semitone. Their
                                   // circular mean estimates a common tuning offset for the track.
                                   const double angle = 2 * std::numbers::pi * midi;
                                   x += static_cast<double> (level) * std::cos (angle);
                                   y += static_cast<double> (level) * std::sin (angle);
                                   weight += static_cast<double> (level);
                               }
                               peaks.push_back (std::move (frame));
                               times.push_back (spectral.time (index));
                           });
    // Fall back to A440 if pitch offsets are too dispersed to agree.
    tuning = std::hypot (x, y) > 0.3 * weight ? std::atan2 (y, x) / (2 * std::numbers::pi) : 0;
    // Preserve register before octave folding. Peaks arrive in ascending
    // frequency order. Ignore weak leakage below the lowest played note.
    for (const auto& frame : peaks)
    {
        std::vector<float> chroma (12, 0.0f);
        std::set<int> notes;
        float loudest = 0;
        for (const auto& peak : frame)
            loudest = std::max (loudest, peak.level);
        const float threshold = loudest * 0.12f;
        std::optional<int> lowest;
        for (size_t index = 0; index < frame.size(); ++index)
        {
            const double midi = frame[index].midi - tuning;
            const int pitch = static_cast<int> (std::round (midi)) % 12;
            if (midi < 60.5 && frame[index].level >= threshold)
            {
                notes.insert (pitch);
                if (index == 0)
                    lowest = pitch;
            }
            // Roll off high partials that can masquerade as extensions.
            const auto rolloff = static_cast<float> (std::exp2 (std::min (0.0, (65 - midi) / 8)));
            chroma[static_cast<size_t> (pitch)] += frame[index].level * rolloff;
        }
        bassNotes.push_back (lowest);
        lowNotes.push_back (std::move (notes));
        frames.push_back (std::move (chroma));
    }
    hopSeconds = static_cast<double> (spectral.hop()) / sampleRate;
}
} // namespace gc
