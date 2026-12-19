#include "gc/audio/VocalLeveler.h"

#include "gc/audio/AudioFileIO.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gc::audio
{
void VocalLeveler::render (const juce::File& input, const juce::File& output)
{
    auto audio = AudioFileIO::readAll (input);
    auto& buffer = audio.buffer;
    const auto sampleRate = audio.sampleRate;
    const auto frames = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();
    const auto write = [&] { AudioFileIO::write (output, buffer, sampleRate, WriterSpec::scratch()); };

    const auto hopFrames = std::max (1, static_cast<int> (hop * sampleRate));
    const auto hops = (frames + hopFrames - 1) / hopFrames;
    std::vector<double> power (static_cast<std::size_t> (hops), 0.0);
    std::vector<float> peak (static_cast<std::size_t> (hops), 0.0f);
    for (int h = 0; h < hops; ++h)
    {
        const auto from = h * hopFrames, to = std::min (frames, from + hopFrames);
        double sum = 0;
        float p = 0;
        for (int c = 0; c < channels; ++c)
        {
            const auto* x = buffer.getReadPointer (c);
            for (int i = from; i < to; ++i)
            {
                sum += static_cast<double> (x[i] * x[i]);
                p = std::max (p, std::abs (x[i]));
            }
        }
        power[static_cast<std::size_t> (h)] = sum / static_cast<double> (std::max (1, (to - from) * channels));
        peak[static_cast<std::size_t> (h)] = p;
    }
    const auto at = [] (auto& values, int index) -> auto& { return values[static_cast<std::size_t> (index)]; };

    // Phrase loudness: mean power over a centred window, active hops only.
    const auto half = std::max (1, static_cast<int> (loudnessWindow / hop / 2));
    std::vector<bool> active (static_cast<std::size_t> (hops));
    for (int h = 0; h < hops; ++h)
        active[static_cast<std::size_t> (h)] = 10 * std::log10 (at (power, h) + 1e-20) > gateDB;
    std::vector<double> loudness (static_cast<std::size_t> (hops), -200.0);
    std::vector<double> activeLoudness;
    for (int h = 0; h < hops; ++h)
    {
        if (! active[static_cast<std::size_t> (h)])
            continue;
        double sum = 0;
        int n = 0;
        for (int k = std::max (0, h - half); k <= std::min (hops - 1, h + half); ++k)
            if (active[static_cast<std::size_t> (k)])
            {
                sum += at (power, k);
                ++n;
            }
        at (loudness, h) = 10 * std::log10 (sum / n + 1e-20);
        activeLoudness.push_back (at (loudness, h));
    }
    // Target: the stem's loud phrases (90th percentile), so leveling lifts quiet ones.
    if (activeLoudness.empty())
        return write();
    std::sort (activeLoudness.begin(), activeLoudness.end());
    const auto count = static_cast<int> (activeLoudness.size());
    const auto target = at (activeLoudness, std::min (count - 1, static_cast<int> (count * 0.9)));

    std::vector<double> gainDB (static_cast<std::size_t> (hops), 0.0);
    for (int h = 0; h < hops; ++h)
        if (active[static_cast<std::size_t> (h)])
            at (gainDB, h) = std::min (std::max (target - at (loudness, h), -maxCutDB), maxBoostDB);
    const auto smooth = std::max (1, static_cast<int> (gainSmoothing / hop / 2));
    std::vector<double> smoothed (static_cast<std::size_t> (hops));
    for (int h = 0; h < hops; ++h)
    {
        const auto lower = std::max (0, h - smooth), upper = std::min (hops - 1, h + smooth);
        double sum = 0;
        for (int k = lower; k <= upper; ++k)
            sum += at (gainDB, k);
        at (smoothed, h) = sum / (upper - lower + 1);
    }
    // Never push a peak past the ceiling (checked against neighbours too,
    // because the gain is interpolated between hop centres).
    std::vector<float> gain (static_cast<std::size_t> (hops));
    for (int h = 0; h < hops; ++h)
    {
        at (gain, h) = static_cast<float> (std::pow (10.0, at (smoothed, h) / 20));
        float p = 0;
        for (int k = std::max (0, h - 1); k <= std::min (hops - 1, h + 1); ++k)
            p = std::max (p, at (peak, k));
        if (p > 0)
            at (gain, h) = std::min (at (gain, h), ceiling / p);
    }

    for (int i = 0; i < frames; ++i)
    {
        const auto position = static_cast<double> (i) / hopFrames - 0.5;
        const auto h0 = std::max (0, std::min (hops - 1, static_cast<int> (std::floor (position))));
        const auto h1 = std::min (hops - 1, h0 + 1);
        const auto t = static_cast<float> (std::min (std::max (position - h0, 0.0), 1.0));
        const auto g = at (gain, h0) + (at (gain, h1) - at (gain, h0)) * t;
        for (int c = 0; c < channels; ++c)
        {
            auto* x = buffer.getWritePointer (c);
            x[i] = std::min (std::max (x[i] * g, -ceiling), ceiling);
        }
    }
    write();
}
} // namespace gc::audio
