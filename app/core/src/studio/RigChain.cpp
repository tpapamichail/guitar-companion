#include "gc/studio/RigChain.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gc::studio
{
namespace
{
    constexpr double pi = 3.14159265358979323846;

    float decibelsToGain (float decibels)
    {
        return std::pow (10.0f, decibels / 20.0f);
    }

    /** Transposed direct form II biquad; RBJ cookbook coefficients computed
        without allocating (juce::dsp::IIR::Coefficients allocates). */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;

        float process (float input) noexcept
        {
            const double x = input;
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return static_cast<float> (y);
        }

        void reset() noexcept { z1 = z2 = 0; }

        void set (double nb0, double nb1, double nb2, double a0, double na1, double na2) noexcept
        {
            b0 = nb0 / a0;
            b1 = nb1 / a0;
            b2 = nb2 / a0;
            a1 = na1 / a0;
            a2 = na2 / a0;
        }

        /** Shelf slope S = 1. */
        void setLowShelf (double sampleRate, double frequency, double gainDB) noexcept
        {
            const auto A = std::pow (10.0, gainDB / 40), w = 2 * pi * frequency / sampleRate;
            const auto cosw = std::cos (w), alpha = std::sin (w) / 2 * std::sqrt (2.0);
            const auto sqrtA2alpha = 2 * std::sqrt (A) * alpha;
            set (A * ((A + 1) - (A - 1) * cosw + sqrtA2alpha), 2 * A * ((A - 1) - (A + 1) * cosw),
                 A * ((A + 1) - (A - 1) * cosw - sqrtA2alpha), (A + 1) + (A - 1) * cosw + sqrtA2alpha,
                 -2 * ((A - 1) + (A + 1) * cosw), (A + 1) + (A - 1) * cosw - sqrtA2alpha);
        }

        void setHighShelf (double sampleRate, double frequency, double gainDB) noexcept
        {
            const auto A = std::pow (10.0, gainDB / 40), w = 2 * pi * frequency / sampleRate;
            const auto cosw = std::cos (w), alpha = std::sin (w) / 2 * std::sqrt (2.0);
            const auto sqrtA2alpha = 2 * std::sqrt (A) * alpha;
            set (A * ((A + 1) + (A - 1) * cosw + sqrtA2alpha), -2 * A * ((A - 1) + (A + 1) * cosw),
                 A * ((A + 1) + (A - 1) * cosw - sqrtA2alpha), (A + 1) - (A - 1) * cosw + sqrtA2alpha,
                 2 * ((A - 1) - (A + 1) * cosw), (A + 1) - (A - 1) * cosw - sqrtA2alpha);
        }

        /** Peaking EQ with the bandwidth in octaves (AVAudioUnitEQ's parametric band). */
        void setPeak (double sampleRate, double frequency, double octaves, double gainDB) noexcept
        {
            const auto A = std::pow (10.0, gainDB / 40), w = 2 * pi * frequency / sampleRate;
            const auto sinw = std::sin (w), cosw = std::cos (w);
            const auto alpha = sinw * std::sinh (std::log (2.0) / 2 * octaves * w / sinw);
            set (1 + alpha * A, -2 * cosw, 1 - alpha * A, 1 + alpha / A, -2 * cosw, 1 - alpha / A);
        }
    };

    /** Cubic soft clipper: 1.5 (u − u³/3) on u = clamp (x, ±1), so it saturates at ±1. */
    float cubicShape (float x) noexcept
    {
        const auto u = std::clamp (x, -1.0f, 1.0f);
        return 1.5f * (u - u * u * u / 3.0f);
    }
} // namespace

struct RigChain::Dsp
{
    /** The settings as the audio thread reads them (written by setSettings). */
    struct Shared
    {
        std::atomic<float> inputGainDB { 0 }, bass { 0 }, mid { 0 }, treble { 0 }, drive { 0 };
        std::atomic<float> delayMix { 0 }, delayTime { 0.35f }, delayFeedback { 0.3f }, reverbMix { 0 };
        std::atomic<float> monitorGain { 0.8f };
        std::atomic<unsigned> version { 1 };
    } shared;

    unsigned appliedVersion = 0;
    bool snapNextUpdate = true;
    double sampleRate = 48000;

    juce::SmoothedValue<float> inputGain, monitorGain, driveMix, delayWet, delaySamples;
    float drivePreGain = 1, driveAmount = 0, feedback = 0, reverbAmount = 0;
    Biquad low, mid, high;

    std::vector<float> delayLine;
    int delayWrite = 0;
    float delayLowpassState = 0, delayLowpassCoefficient = 0;

    juce::Reverb reverb;
    bool reverbActive = false;

    void prepare (double sr)
    {
        sampleRate = sr;
        delayLine.assign (static_cast<size_t> (std::ceil (RigSettings::delayTimeMax * sr)) + 4, 0.0f);
        delayWrite = 0;
        delayLowpassCoefficient = static_cast<float> (1 - std::exp (-2 * pi * 6000 / sr));
        reverb.setSampleRate (sr);
        constexpr double ramp = 0.02;
        for (auto* value : { &inputGain, &monitorGain, &driveMix, &delayWet })
            value->reset (sr, ramp);
        delaySamples.reset (sr, 0.05);
        reset();
    }

    void reset()
    {
        std::fill (delayLine.begin(), delayLine.end(), 0.0f);
        delayLowpassState = 0;
        reverb.reset();
        low.reset();
        mid.reset();
        high.reset();
        appliedVersion = 0;
        snapNextUpdate = true;
    }

    /** Audio thread, at the start of each block. */
    void update() noexcept
    {
        const auto version = shared.version.load (std::memory_order_acquire);
        if (version == appliedVersion)
            return;
        appliedVersion = version;
        const auto bassDB = shared.bass.load(), midDB = shared.mid.load(), trebleDB = shared.treble.load();
        low.setLowShelf (sampleRate, 100, bassDB);
        mid.setPeak (sampleRate, 800, 1.5, midDB);
        high.setHighShelf (sampleRate, 3200, trebleDB);

        driveAmount = shared.drive.load();
        drivePreGain = decibelsToGain (-12 + 24 * driveAmount);
        feedback = shared.delayFeedback.load();
        const auto newReverb = shared.reverbMix.load();
        if (newReverb > 0)
        {
            juce::Reverb::Parameters parameters; // a medium room
            parameters.roomSize = 0.5f;
            parameters.damping = 0.5f;
            parameters.width = 1.0f;
            // juce::Reverb scales dry by 2 and wet by 3 (width 1): gains (1 − mix) and mix.
            parameters.dryLevel = (1 - newReverb) / 2;
            parameters.wetLevel = newReverb / 3;
            reverb.setParameters (parameters);
        }
        else if (reverbActive)
        {
            reverb.reset();
        }
        reverbActive = newReverb > 0;
        reverbAmount = newReverb;

        const auto targets = { std::pair { &inputGain, decibelsToGain (shared.inputGainDB.load()) },
                               std::pair { &monitorGain, shared.monitorGain.load() },
                               std::pair { &driveMix, driveAmount > 0 ? std::min (1.0f, 0.4f + driveAmount) : 0.0f },
                               std::pair { &delayWet, shared.delayMix.load() },
                               std::pair { &delaySamples, static_cast<float> (shared.delayTime.load() * sampleRate) } };
        for (const auto& [value, target] : targets)
        {
            if (snapNextUpdate)
                value->setCurrentAndTargetValue (target);
            else
                value->setTargetValue (target);
        }
        snapNextUpdate = false;
    }

    float delayed (float delay) const noexcept
    {
        const auto size = static_cast<int> (delayLine.size());
        const auto position = static_cast<float> (delayWrite) - delay;
        const auto floored = std::floor (position);
        const auto fraction = position - floored;
        auto index = static_cast<int> (floored) % size;
        if (index < 0)
            index += size;
        const auto next = (index + 1) % size;
        return delayLine[static_cast<size_t> (index)] * (1 - fraction) + delayLine[static_cast<size_t> (next)] * fraction;
    }

    void process (const float* input, const RigBuffers& out, int frames, RigInsert* slot) noexcept
    {
        update();
        auto* left = out.capture[0];
        auto* right = out.capture[1];
        for (int i = 0; i < frames; ++i)
        {
            auto x = input[i] * inputGain.getNextValue();
            x = high.process (mid.process (low.process (x)));
            out.dry[i] = x;

            const auto driveWet = driveMix.getNextValue();
            if (driveWet > 0)
                x = (1 - driveWet) * x + driveWet * cubicShape (x * drivePreGain);

            // The delay line always runs so switching it on is seamless.
            const auto echo = delayed (std::max (1.0f, delaySamples.getNextValue()));
            delayLowpassState += delayLowpassCoefficient * (echo - delayLowpassState);
            delayLine[static_cast<size_t> (delayWrite)] = x + feedback * delayLowpassState;
            delayWrite = (delayWrite + 1) % static_cast<int> (delayLine.size());
            const auto wet = delayWet.getNextValue();
            if (wet > 0)
                x = (1 - wet) * x + wet * delayLowpassState;

            left[i] = x;
            right[i] = x;
        }
        if (reverbActive)
            reverb.processStereo (left, right, frames);
        if (slot != nullptr)
            slot->process (left, right, frames);
        for (int i = 0; i < frames; ++i)
        {
            const auto gain = monitorGain.getNextValue();
            out.monitor[0][i] = left[i] * gain;
            out.monitor[1][i] = right[i] * gain;
        }
    }
};

RigChain::RigChain() : dsp (std::make_unique<Dsp>())
{
    setSettings (current);
}

RigChain::~RigChain() = default;

void RigChain::prepare (double sampleRate, int maxBlockFrames)
{
    rate = sampleRate;
    maxBlock = maxBlockFrames;
    dsp->prepare (sampleRate);
    if (auto* active = insert.load())
        active->prepare (sampleRate, maxBlockFrames);
}

void RigChain::setSettings (const RigSettings& settings)
{
    current = settings.clamped();
    auto& shared = dsp->shared;
    shared.inputGainDB = current.inputGainDB;
    shared.bass = current.bass;
    shared.mid = current.mid;
    shared.treble = current.treble;
    shared.drive = current.drive;
    shared.delayMix = current.delayMix;
    shared.delayTime = static_cast<float> (current.delayTime);
    shared.delayFeedback = current.delayFeedback;
    shared.reverbMix = current.reverbMix;
    shared.monitorGain = current.monitoring ? current.outputVolume : 0.0f;
    shared.version.fetch_add (1, std::memory_order_release);
}

RigSettings RigChain::settings() const
{
    return current;
}

void RigChain::setInsert (RigInsert* newInsert)
{
    if (newInsert != nullptr && rate > 0)
        newInsert->prepare (rate, maxBlock);
    insert.store (newInsert);
}

int RigChain::latencySamples() const
{
    const auto* active = insert.load();
    return active != nullptr ? active->latencySamples() : 0;
}

void RigChain::reset()
{
    dsp->reset();
}

void RigChain::process (const float* input, const RigBuffers& output, int frames) noexcept
{
    if (frames <= 0 || rate <= 0)
        return;
    dsp->process (input, output, frames, insert.load (std::memory_order_acquire));
}

RigChain::OfflineRender RigChain::renderOffline (const std::function<void (float*, int)>& pull, double seconds)
{
    constexpr int block = 1024;
    if (rate <= 0)
        prepare (48000, block);
    const auto total = static_cast<int> (seconds * rate);
    OfflineRender result;
    result.monitor.setSize (2, total);
    result.capture.setSize (2, total);
    result.dry.assign (static_cast<size_t> (total), 0.0f);
    std::vector<float> input (block, 0.0f);
    for (int done = 0; done < total;)
    {
        const auto frames = std::min ({ block, total - done, maxBlock > 0 ? maxBlock : block });
        std::fill (input.begin(), input.end(), 0.0f);
        pull (input.data(), frames);
        RigBuffers buffers;
        buffers.dry = result.dry.data() + done;
        buffers.capture[0] = result.capture.getWritePointer (0, done);
        buffers.capture[1] = result.capture.getWritePointer (1, done);
        buffers.monitor[0] = result.monitor.getWritePointer (0, done);
        buffers.monitor[1] = result.monitor.getWritePointer (1, done);
        process (input.data(), buffers, frames);
        done += frames;
    }
    return result;
}
} // namespace gc::studio
