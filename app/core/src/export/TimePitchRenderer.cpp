#include "gc/export/TimePitchRenderer.h"

#include "gc/audio/Stretcher.h"

namespace gc
{
float TimePitchRenderer::process (const juce::File& source, const juce::File& destination, float rate, float pitchSemitones,
                                  const audio::WriterSpec& spec)
{
    // Stretcher::processFile clamps to the offline range (0.25…4, ±24 st) and
    // compensates the stretcher's latency, so the output lines up with the input.
    return audio::Stretcher::processFile (source, destination, rate, pitchSemitones, spec);
}
} // namespace gc
