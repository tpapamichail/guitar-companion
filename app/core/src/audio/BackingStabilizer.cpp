#include "gc/audio/BackingStabilizer.h"

#include "gc/audio/AudioFileIO.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace gc::audio
{
namespace
{
using Readers = std::map<StemKind, std::unique_ptr<juce::AudioFormatReader>>;

void checkCancelled (const process::CancelToken* cancel)
{
    if (cancel != nullptr && cancel->isCancelled())
        throw ProcessingCancelled();
}

std::unique_ptr<juce::AudioFormatReader> open (const juce::File& file)
{
    auto reader = AudioFileIO::openReader (file);
    if (reader == nullptr)
        throw std::runtime_error ("cannot read audio from " + file.getFullPathName().toStdString());
    return reader;
}

double db (double power) { return 10 * std::log10 (power + 1e-20); }

std::vector<double> smooth (const std::vector<double>& values)
{
    const auto count = static_cast<int> (values.size());
    std::vector<double> result (values.size());
    for (int i = 0; i < count; ++i)
    {
        const auto lower = std::max (0, i - 5), upper = std::min (count - 1, i + 5);
        double sum = 0;
        for (int k = lower; k <= upper; ++k)
            sum += values[static_cast<std::size_t> (k)];
        result[static_cast<std::size_t> (i)] = sum / (upper - lower + 1);
    }
    return result;
}

double meanSquare (const float* x, int n)
{
    double sum = 0;
    for (int i = 0; i < n; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return n > 0 ? sum / n : 0;
}

/** Streams one hop (50 ms) at a time, keeping only powers and peak values. */
std::vector<float> analyze (juce::AudioFormatReader& vocals, const Readers& band, int hop, const process::CancelToken* cancel)
{
    const auto channels = static_cast<int> (vocals.numChannels);
    const auto length = vocals.lengthInSamples;
    juce::AudioBuffer<float> buffer (channels, hop), sum (channels, hop);
    std::vector<double> voice, music;
    std::vector<float> peaks;
    for (juce::int64 position = 0; position < length; position += hop)
    {
        checkCancelled (cancel);
        const auto n = static_cast<int> (std::min<juce::int64> (hop, length - position));
        vocals.read (&buffer, 0, n, position, true, true);
        double vocalPower = 0, musicPower = 0;
        float peak = 0;
        for (int ch = 0; ch < channels; ++ch)
            vocalPower += meanSquare (buffer.getReadPointer (ch), n);
        sum.clear (0, n);
        for (const auto& [kind, reader] : band)
        {
            reader->read (&buffer, 0, n, position, true, true);
            for (int ch = 0; ch < channels; ++ch)
            {
                peak = std::max (peak, buffer.getMagnitude (ch, 0, n));
                sum.addFrom (ch, 0, buffer, ch, 0, n);
            }
        }
        for (int ch = 0; ch < channels; ++ch)
        {
            musicPower += meanSquare (sum.getReadPointer (ch), n);
            peak = std::max (peak, sum.getMagnitude (ch, 0, n));
        }
        voice.push_back (vocalPower / channels);
        music.push_back (musicPower / channels);
        peaks.push_back (peak);
    }
    return BackingStabilizer::gains (voice, music, peaks);
}

/** Applies the gain curve, ramping linearly across each hop, into a float WAV. */
void render (juce::AudioFormatReader& input, const std::vector<float>& gain, int hop, const juce::File& destination,
             const process::CancelToken* cancel)
{
    const auto channels = static_cast<int> (input.numChannels);
    const auto length = input.lengthInSamples;
    auto writer = AudioFileIO::createWriter (destination, WriterSpec::scratch(), input.sampleRate, channels);
    juce::AudioBuffer<float> buffer (channels, hop);
    const auto count = static_cast<int> (gain.size());
    for (int i = 0; i < count; ++i)
    {
        checkCancelled (cancel);
        const auto position = static_cast<juce::int64> (i) * hop;
        const auto n = static_cast<int> (std::min<juce::int64> (hop, length - position));
        if (n <= 0)
            break;
        input.read (&buffer, 0, n, position, true, true);
        const auto start = gain[static_cast<std::size_t> (i)];
        const auto step = (gain[static_cast<std::size_t> (std::min (i + 1, count - 1))] - start) / static_cast<float> (hop);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = buffer.getWritePointer (ch);
            for (int k = 0; k < n; ++k)
                x[k] *= start + step * static_cast<float> (k);
        }
        if (! writer->writeFromAudioSampleBuffer (buffer, 0, n))
            throw std::runtime_error ("cannot write audio to " + destination.getFullPathName().toStdString());
    }
}
} // namespace

std::map<StemKind, juce::File> BackingStabilizer::processedStems (const std::map<StemKind, juce::File>& stems,
                                                                  const process::CancelToken* cancel)
{
    const auto voice = stems.find (StemKind::vocals);
    if (voice == stems.end() || stems.size() < 2)
        return stems;
    const auto parent = voice->second.getParentDirectory();
    const auto folder = parent.getChildFile (folderName);
    auto result = stems;
    for (auto& [kind, file] : result)
        if (kind != StemKind::vocals)
            file = folder.getChildFile (juce::String (std::string (toString (kind))) + ".wav");
    const auto cached = [&]
    {
        return std::all_of (result.begin(), result.end(),
                            [] (const auto& entry) { return entry.first == StemKind::vocals || entry.second.existsAsFile(); });
    };
    if (cached())
        return result;

    auto vocals = open (voice->second);
    Readers band;
    for (const auto& [kind, file] : stems)
        if (kind != StemKind::vocals)
            band.emplace (kind, open (file));
    for (const auto& [kind, reader] : band)
        if (reader->lengthInSamples != vocals->lengthInSamples || reader->numChannels != vocals->numChannels
            || std::abs (reader->sampleRate - vocals->sampleRate) > 0.0)
            throw MismatchedStemsError ("Backing and vocals must have the same audio format and length");
    if (vocals->numChannels == 0 || vocals->sampleRate <= 0)
        throw MismatchedStemsError ("The vocals have no audio");

    const auto hop = std::max (1, static_cast<int> (vocals->sampleRate / hopsPerSecond));
    const auto gain = analyze (*vocals, band, hop, cancel);
    if (std::none_of (gain.begin(), gain.end(), [] (float g) { return g > 1.0f; }))
        return stems;

    const auto temp = parent.getChildFile (".backing-" + juce::Uuid().toString());
    if (! temp.createDirectory())
        throw std::runtime_error ("cannot create " + temp.getFullPathName().toStdString());
    try
    {
        for (const auto& [kind, reader] : band)
            render (*reader, gain, hop, temp.getChildFile (juce::String (std::string (toString (kind))) + ".wav"), cancel);
    }
    catch (...)
    {
        temp.deleteRecursively();
        throw;
    }
    // One rename publishes every lane; a concurrent run that won the race is fine.
    const auto moved = temp.moveFileTo (folder);
    temp.deleteRecursively();
    if (! moved && ! cached())
        throw std::runtime_error ("cannot publish " + folder.getFullPathName().toStdString());
    return result;
}

std::vector<float> BackingStabilizer::gains (const std::vector<double>& voice, const std::vector<double>& music,
                                             const std::vector<float>& peaks)
{
    const auto count = static_cast<int> (music.size());
    if (count <= hopsPerSecond || voice.size() != music.size() || peaks.size() != music.size())
        return {};
    const auto at = [] (auto& values, int index) -> auto& { return values[static_cast<std::size_t> (index)]; };
    const auto v = smooth (voice), b = smooth (music);
    std::vector<double> level (b.size()), combined (b.size()), share (b.size());
    for (int i = 0; i < count; ++i)
    {
        at (level, i) = db (at (b, i));
        at (combined, i) = db (at (b, i) + at (v, i));
        at (share, i) = at (combined, i) - at (level, i);
    }

    // Fit the drop in backing level against the change in vocal share
    // over one second. A fixed backing with a vocal added has slope 0,
    // a mix held at constant power while the voice enters has slope 1.
    double cross = 0, energy = 0;
    for (int i = hopsPerSecond; i < count; ++i)
    {
        const auto j = i - hopsPerSecond;
        const auto drop = at (level, j) - at (level, i), change = at (share, i) - at (share, j);
        if (! (change > 0) || ! (db (at (v, i)) > db (at (v, j)) + 1) || ! (std::min (at (level, i), at (level, j)) > -40)
            || ! (std::abs (drop) < 8))
            continue;
        cross += drop * change;
        energy += change * change;
    }
    const auto confidence = std::min (1.0, std::max (0.0, (cross / std::max (energy, 1.0) - 0.4) / 0.3));
    if (! (confidence > 0))
        return {};

    // Use nearby music with little singing as a reference. Ignore breaks,
    // fades, and changes of section where the whole mix changes level.
    std::vector<bool> reference (b.size());
    for (int i = 0; i < count; ++i)
        reference[static_cast<std::size_t> (i)] = at (level, i) > -45 && db (at (v, i)) < at (level, i) - 9;
    std::vector<double> boost (b.size(), 0.0);
    constexpr int radius = 110; // 5.5 seconds either side
    std::vector<double> nearby;
    for (int i = 0; i < count; ++i)
    {
        if (! (at (level, i) > -45 && db (at (v, i)) > -42 && at (share, i) > 0.35))
            continue;
        nearby.clear();
        for (int k = std::max (0, i - radius); k <= std::min (count - 1, i + radius); ++k)
            if (reference[static_cast<std::size_t> (k)])
                nearby.push_back (at (level, k));
        if (nearby.size() < 6)
            continue;
        std::sort (nearby.begin(), nearby.end());
        const auto target = nearby[static_cast<std::size_t> (static_cast<double> (nearby.size()) * 0.65)];
        const auto dip = target - at (level, i);
        const auto similar = std::min (1.0, std::max (0.0, (4 - std::abs (target - at (combined, i))) / 2));
        const auto presence = std::min (1.0, std::max (0.0, (10 - dip) / 3));
        at (boost, i) = std::max (0.0, std::min ({ 4.0, dip, at (share, i) - 0.35 })) * confidence * similar * presence;
    }

    // Limit both endpoints of each ramp and ease into and out of peaks.
    auto curve = smooth (boost);
    for (int i = 0; i < count; ++i)
    {
        const auto peak = std::max (at (peaks, i), at (peaks, std::max (0, i - 1)));
        if (peak > 0)
            at (curve, i) = std::min (at (curve, i), std::max (0.0, 20 * std::log10 (0.99 / static_cast<double> (peak))));
        if (i > 0)
            at (curve, i) = std::min (at (curve, i), at (curve, i - 1) + 0.5);
    }
    for (int i = count - 2; i >= 0; --i)
        at (curve, i) = std::min (at (curve, i), at (curve, i + 1) + 0.5);
    std::vector<float> result (curve.size());
    for (int i = 0; i < count; ++i)
        at (result, i) = static_cast<float> (std::pow (10.0, at (curve, i) / 20));
    return result;
}
} // namespace gc::audio
