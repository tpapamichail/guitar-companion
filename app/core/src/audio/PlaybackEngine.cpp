#include "gc/audio/PlaybackEngine.h"

#include "gc/audio/LoopCrossfade.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace gc::audio
{
namespace detail
{
    /** One lane of a graph: its audio, mix, meter and (when looping) its crossfaded tail. */
    struct GraphLane
    {
        LaneId id;
        std::shared_ptr<const LaneSource> source;
        std::shared_ptr<LaneMix> mix;
        std::shared_ptr<StemMeter> meter; ///< stems only
        juce::AudioBuffer<float> tail; ///< numChannels × Graph::tailLength

        // Render-thread state
        Ramp left, right;
        bool primed = false;
        float blockPeak = 0;
    };

    /** Everything the render thread needs, immutable once published (except the
        render-thread state of its lanes). Freed on the message thread only. */
    struct Graph
    {
        double sampleRate = 0;
        juce::int64 length = 0;
        std::vector<GraphLane> lanes;
        std::optional<LoopBounds> loop;
        juce::int64 tailLength = 0;
    };
} // namespace detail

using detail::Graph;
using detail::GraphLane;

/** Single-writer seqlock for a small trivially copyable value. The reader never
    blocks the writer; tryRead() fails (and the caller retries later) while a write
    is in progress. */
template <typename T>
class PlaybackEngine::SeqLock
{
    static_assert (std::is_trivially_copyable_v<T>);
    static constexpr size_t words = (sizeof (T) + sizeof (std::uint64_t) - 1) / sizeof (std::uint64_t);

public:
    explicit SeqLock (const T& initial) { write (initial); }

    void write (const T& value) noexcept
    {
        std::array<std::uint64_t, words> raw {};
        std::memcpy (raw.data(), &value, sizeof (T));
        const auto v = version.load (std::memory_order_relaxed);
        version.store (v + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        for (size_t i = 0; i < words; ++i)
            data[i].store (raw[i], std::memory_order_relaxed);
        version.store (v + 2, std::memory_order_release);
    }

    bool tryRead (T& value) const noexcept
    {
        const auto before = version.load (std::memory_order_acquire);
        if ((before & 1u) != 0)
            return false;
        std::array<std::uint64_t, words> raw {};
        for (size_t i = 0; i < words; ++i)
            raw[i] = data[i].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        if (version.load (std::memory_order_relaxed) != before)
            return false;
        std::memcpy (&value, raw.data(), sizeof (T));
        return true;
    }

    /** Message thread only: the writer finishes within a few instructions. */
    T read() const noexcept
    {
        T value {};
        while (! tryRead (value))
        {
        }
        return value;
    }

private:
    std::atomic<std::uint32_t> version { 0 };
    std::array<std::atomic<std::uint64_t>, words> data {};
};

struct PlaybackEngine::Retired
{
    std::unique_ptr<Graph> graph;
    std::uint64_t supersededAt = 0; ///< seq of the first request without this graph
};

// MARK: - Errors

namespace
{
    std::string describe (PlayerError::Kind kind, const std::string& detail)
    {
        switch (kind)
        {
            case PlayerError::Kind::noStems:
                return "There are no stems to play.";
            case PlayerError::Kind::mismatchedStems:
                return "Stems are not aligned: " + detail;
            case PlayerError::Kind::unreadable:
                break;
        }
        return "The audio file could not be read: " + detail;
    }

    std::string name (StemKind kind) { return std::string (toString (kind)); }
} // namespace

PlayerError::PlayerError (Kind kind, const std::string& detail)
    : std::runtime_error (describe (kind, detail)), errorKind (kind), errorDetail (detail)
{
}

// MARK: - Lifetime

PlaybackEngine::PlaybackEngine()
    : requests (std::make_unique<SeqLock<Request>> (Request {})),
      published (std::make_unique<SeqLock<Published>> (Published {}))
{
}

PlaybackEngine::~PlaybackEngine() = default;

// MARK: - Loading

void PlaybackEngine::load (const std::map<StemKind, juce::File>& stems)
{
    if (stems.empty())
        throw PlayerError (PlayerError::Kind::noStems);
    std::map<LaneId, std::shared_ptr<const LaneSource>> files;
    for (const auto& [kind, file] : stems)
        files[LaneId::forStem (kind)] = LaneSource::open (file);
    const auto& reference = *files.begin()->second;
    for (const auto& [id, source] : files)
    {
        if (source->sampleRate() != reference.sampleRate())
            throw PlayerError (PlayerError::Kind::mismatchedStems, name (id.stem) + " has a different sample rate");
        if (source->length() != reference.length())
            throw PlayerError (PlayerError::Kind::mismatchedStems, name (id.stem) + " has a different length");
    }

    laneSources = std::move (files);
    laneMixes.clear();
    meters.clear();
    std::vector<StemKind> kinds;
    for (const auto& [id, source] : laneSources)
    {
        laneMixes[id] = std::make_shared<LaneMix>();
        meters[id.stem] = std::make_shared<StemMeter>();
        kinds.push_back (id.stem);
    }
    songRate = reference.sampleRate();
    songLength = reference.length();
    apply (MixerState (kinds));
    publish (makeGraph (laneSources), { false, false, 0 });
}

void PlaybackEngine::unload()
{
    laneSources.clear();
    laneMixes.clear();
    meters.clear();
    songLength = 0;
    publish (nullptr, { false, false, 0 });
}

bool PlaybackEngine::isLoaded() const noexcept { return ! laneSources.empty(); }

void PlaybackEngine::replaceStem (StemKind kind, const juce::File& file) { replaceStems ({ { kind, file } }); }

void PlaybackEngine::replaceStems (const std::map<StemKind, juce::File>& stems)
{
    std::map<LaneId, std::shared_ptr<const LaneSource>> files;
    for (const auto& [kind, file] : stems)
    {
        const auto id = LaneId::forStem (kind);
        auto source = LaneSource::open (file);
        const auto current = laneSources.find (id);
        if (current == laneSources.end() || source->length() != songLength || source->sampleRate() != songRate
            || source->numChannels() != current->second->numChannels())
            throw PlayerError (PlayerError::Kind::mismatchedStems, "replacement for " + name (kind) + " does not match the stems");
        files[id] = std::move (source);
    }
    if (files.empty())
        return;
    const auto playing = expectedTransport().playing;
    for (auto& [id, source] : files)
        laneSources[id] = std::move (source);
    publish (makeGraph (laneSources), continuing (playing));
}

std::vector<StemKind> PlaybackEngine::stems() const
{
    std::vector<StemKind> kinds;
    for (const auto& [id, source] : laneSources)
        if (id.type == LaneId::Type::stem)
            kinds.push_back (id.stem);
    return kinds;
}

double PlaybackEngine::duration() const noexcept { return static_cast<double> (songLength) / songRate; }

double PlaybackEngine::sampleRate() const noexcept { return songRate; }

juce::int64 PlaybackEngine::length() const noexcept { return songLength; }

// MARK: - Mixer

void PlaybackEngine::apply (const MixerState& state)
{
    mixerState = state;
    for (const auto& [id, mix] : laneMixes)
    {
        if (id.type != LaneId::Type::stem)
            continue;
        mix->gain.store (state.effectiveGain (id.stem), std::memory_order_relaxed);
        mix->pan.store (std::clamp (state[id.stem].pan, -1.0f, 1.0f), std::memory_order_relaxed);
    }
    masterGain.store (std::clamp (state.masterVolume, 0.0f, 1.0f), std::memory_order_relaxed);
}

float PlaybackEngine::meterLevel (StemKind kind) const
{
    const auto meter = meters.find (kind);
    if (meter == meters.end() || ! isPlaying())
        return 0;
    return meter->second->level (mixerState.effectiveGain (kind));
}

// MARK: - Transport

void PlaybackEngine::play()
{
    if (! isLoaded())
        return;
    const auto expected = expectedTransport();
    if (expected.playing)
        return;
    // Count-in (WP5b) starts here.
    publish ({ true, false, expected.frame >= songLength ? 0 : expected.frame });
}

void PlaybackEngine::pause()
{
    if (! expectedTransport().playing)
        return;
    publish (continuing (false));
}

void PlaybackEngine::stop() { publish ({ false, false, 0 }); }

void PlaybackEngine::seek (double seconds)
{
    const auto frame = static_cast<juce::int64> (std::llround (std::clamp (seconds, 0.0, duration()) * songRate));
    publish ({ expectedTransport().playing, false, frame });
}

void PlaybackEngine::setLoop (const std::optional<LoopRegion>& newLoop)
{
    if (newLoop == loopRegion)
        return;
    loopRegion = newLoop;
    if (! isLoaded())
        return;
    publish (makeGraph (laneSources), continuing (expectedTransport().playing));
}

bool PlaybackEngine::isPlaying() const { return expectedTransport().playing; }

bool PlaybackEngine::isLooping() const { return latestGraph != nullptr && latestGraph->loop.has_value() && isPlaying(); }

juce::int64 PlaybackEngine::currentFrame() const { return std::min (expectedTransport().frame, songLength); }

double PlaybackEngine::currentTime() const { return static_cast<double> (currentFrame()) / songRate; }

void PlaybackEngine::dispatchNotifications()
{
    collectGarbage();
    const auto state = readPublished();
    if (state.finishedCount == seenFinishedCount)
        return;
    seenFinishedCount = state.finishedCount;
    // Only when no later request (seek, play, load…) superseded the finished playback.
    if (state.finishedSeq == lastRequest.seq && onPlaybackFinished)
        onPlaybackFinished();
}

// MARK: - Message thread internals

PlaybackEngine::TransportState PlaybackEngine::resolve (const Graph* target, TransportState current,
                                                        const TransportIntent& intent)
{
    if (target == nullptr)
        return {};
    auto frame = std::clamp<juce::int64> (intent.fromCurrent ? current.frame : intent.frame, 0, target->length);
    if (! intent.playing)
        return { false, frame };
    if (target->loop && (frame < target->loop->start || frame >= target->loop->end))
        frame = target->loop->start;
    const auto end = target->loop ? target->loop->end : target->length;
    return { frame < end, frame };
}

PlaybackEngine::Published PlaybackEngine::readPublished() const { return published->read(); }

PlaybackEngine::TransportState PlaybackEngine::expectedTransport() const
{
    const auto state = readPublished();
    const TransportState current { state.playing, state.frame };
    if (state.appliedSeq == lastRequest.seq)
        return current;
    return resolve (latestGraph.get(), current, lastRequest.intent);
}

PlaybackEngine::TransportIntent PlaybackEngine::continuing (bool playing) const
{
    // The render thread only sees the newest request. Continuing from its own frame
    // is right unless an unseen request moved the playhead: then use that frame.
    const auto state = readPublished();
    if (state.appliedSeq == lastRequest.seq || lastRequest.intent.fromCurrent)
        return { playing, true, 0 };
    return { playing, false, expectedTransport().frame };
}

std::unique_ptr<Graph> PlaybackEngine::makeGraph (const std::map<LaneId, std::shared_ptr<const LaneSource>>& sources) const
{
    auto result = std::make_unique<Graph>();
    result->sampleRate = songRate;
    result->length = songLength;
    if (loopRegion)
        result->loop = LoopBounds::make (*loopRegion, songRate, songLength);
    if (result->loop)
        result->tailLength = loopCrossfade::length (*result->loop, songRate);
    result->lanes.reserve (sources.size());
    for (const auto& [id, source] : sources)
    {
        GraphLane lane;
        lane.id = id;
        lane.source = source;
        lane.mix = laneMixes.at (id);
        if (id.type == LaneId::Type::stem)
            lane.meter = meters.at (id.stem);
        if (result->tailLength > 0)
            lane.tail = loopCrossfade::makeTail (*source, *result->loop, result->tailLength);
        result->lanes.push_back (std::move (lane));
    }
    return result;
}

void PlaybackEngine::publish (std::unique_ptr<Graph> next, const TransportIntent& intent)
{
    const auto seq = lastRequest.seq + 1;
    if (latestGraph != nullptr)
        retired.push_back ({ std::move (latestGraph), seq });
    latestGraph = std::move (next);
    publish (intent);
}

void PlaybackEngine::publish (const TransportIntent& intent)
{
    lastRequest = { lastRequest.seq + 1, latestGraph.get(), intent };
    requests->write (lastRequest);
    // Nobody renders while unprepared: apply the request here, so that the state
    // and the garbage collection never wait for a device.
    if (! prepared)
        adoptPendingRequest();
    collectGarbage();
}

void PlaybackEngine::collectGarbage()
{
    const auto applied = readPublished().appliedSeq;
    std::erase_if (retired, [applied] (const Retired& r) { return r.supersededAt <= applied; });
}

// MARK: - Device

void PlaybackEngine::prepareToPlay (double deviceSampleRate, int maximumBlockFrames)
{
    // Device sample rates other than the song's are converted by WP5b's stretcher stage.
    preparedRate = deviceSampleRate;
    maxBlockFrames = std::max (1, maximumBlockFrames);
    submix.setSize (2, maxBlockFrames);
    laneScratch.setSize (2, maxBlockFrames);
    limiter.prepare (deviceSampleRate, 2);
    rampFrames = std::max (1, static_cast<int> (std::lround (gainRampSeconds * deviceSampleRate)));
    adoptPendingRequest();
    prepared = true;
}

void PlaybackEngine::releaseResources()
{
    prepared = false;
    adoptPendingRequest();
    collectGarbage();
}

int PlaybackEngine::latencyFrames() const noexcept { return limiter.latencyFrames(); }

juce::AudioBuffer<float> PlaybackEngine::renderOffline (double seconds)
{
    if (! prepared)
        prepareToPlay (songRate, offlineBlockFrames);
    const auto frames = static_cast<int> (std::max (0.0, seconds * songRate));
    juce::AudioBuffer<float> output (2, frames);
    render (output, 0, frames);
    return output;
}

// MARK: - Render thread

void PlaybackEngine::render (juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept
{
    if (maxBlockFrames <= 0)
    {
        output.clear (startSample, numSamples);
        return;
    }
    const auto outputs = output.getNumChannels();
    for (int done = 0; done < numSamples;)
    {
        const auto n = std::min (maxBlockFrames, numSamples - done);
        renderBlock (n);
        const auto at = startSample + done;
        if (outputs == 1)
        {
            output.copyFrom (0, at, submix.getReadPointer (0), n, 0.5f);
            output.addFrom (0, at, submix.getReadPointer (1), n, 0.5f);
        }
        else
        {
            for (int c = 0; c < outputs; ++c)
            {
                if (c < 2)
                    output.copyFrom (c, at, submix, c, 0, n);
                else
                    output.clear (c, at, n);
            }
        }
        done += n;
    }
}

void PlaybackEngine::adoptPendingRequest() noexcept
{
    Request request;
    if (! requests->tryRead (request) || request.seq == appliedSeq)
        return;
    auto* previous = graph;
    graph = request.graph;
    if (graph != nullptr && graph != previous)
    {
        // Lanes that stay keep their gain ramps, so a graph swap is inaudible.
        for (auto& lane : graph->lanes)
        {
            lane.primed = false;
            if (previous == nullptr)
                continue;
            for (const auto& old : previous->lanes)
            {
                if (old.id == lane.id && old.primed)
                {
                    lane.left = old.left;
                    lane.right = old.right;
                    lane.primed = true;
                    break;
                }
            }
        }
    }
    transport = resolve (graph, transport, request.intent);
    appliedSeq = request.seq;
    // From here on the previous graph is never touched again.
    publishState();
}

void PlaybackEngine::renderBlock (int numFrames) noexcept
{
    adoptPendingRequest();
    submix.clear (0, numFrames);
    if (graph != nullptr && transport.playing)
        renderSong (numFrames);

    // Master volume, then [WP5b: the stretcher], then clip protection.
    masterRamp.setTarget (masterGain.load (std::memory_order_relaxed), rampFrames);
    if (! (masterRamp.isSteady() && masterRamp.current == 1.0f))
    {
        auto* left = submix.getWritePointer (0);
        auto* right = submix.getWritePointer (1);
        for (int i = 0; i < numFrames; ++i)
        {
            const auto gain = masterRamp.next();
            left[i] *= gain;
            right[i] *= gain;
        }
    }
    limiter.process (submix.getArrayOfWritePointers(), 2, numFrames);
    publishState();
}

void PlaybackEngine::renderSong (int numFrames) noexcept
{
    for (auto& lane : graph->lanes)
        lane.blockPeak = 0;

    // Every lane renders the same frames [frame, frame + count) into the same
    // offset of the submix: alignment holds by construction.
    const auto finish = [this]
    {
        transport = { false, graph->length };
        ++finishedCount;
        finishedSeq = appliedSeq;
    };
    int offset = 0;
    while (offset < numFrames && transport.playing)
    {
        const auto end = graph->loop ? graph->loop->end : graph->length;
        if (transport.frame >= end)
        {
            if (! graph->loop)
            {
                finish();
                break;
            }
            transport.frame = graph->loop->start;
        }
        const auto count = static_cast<int> (std::min<juce::int64> (numFrames - offset, end - transport.frame));
        for (auto& lane : graph->lanes)
            renderLane (lane, transport.frame, count, offset);
        transport.frame += count;
        offset += count;
        if (graph->loop && transport.frame >= graph->loop->end)
            transport.frame = graph->loop->start;
    }
    if (transport.playing && ! graph->loop && transport.frame >= graph->length)
        finish();

    for (auto& lane : graph->lanes)
        if (lane.meter != nullptr)
            lane.meter->storePeak (lane.blockPeak);
}

void PlaybackEngine::renderLane (GraphLane& lane, juce::int64 frame, int count, int offset) noexcept
{
    const auto channels = lane.source->numChannels();
    auto* const* scratch = laneScratch.getArrayOfWritePointers();

    // Inside the loop's last tailLength frames, the crossfaded tail replaces the file.
    const auto tailStart = graph->tailLength > 0 ? graph->loop->end - graph->tailLength
                                                 : std::numeric_limits<juce::int64>::max();
    const auto fromFile = frame < tailStart ? static_cast<int> (std::min<juce::int64> (count, tailStart - frame)) : 0;
    lane.source->read (frame, fromFile, scratch, 0);
    if (fromFile < count)
    {
        const auto tailOffset = static_cast<int> (frame + fromFile - tailStart);
        for (int c = 0; c < channels; ++c)
            std::copy_n (lane.tail.getReadPointer (c, tailOffset), count - fromFile, scratch[c] + fromFile);
    }
    for (int c = 0; c < channels; ++c)
    {
        const auto range = juce::FloatVectorOperations::findMinAndMax (scratch[c], count);
        lane.blockPeak = std::max ({ lane.blockPeak, range.getEnd(), -range.getStart() });
    }

    const auto gain = lane.mix->gain.load (std::memory_order_relaxed);
    const auto pan = PanGains::forPan (lane.mix->pan.load (std::memory_order_relaxed), channels);
    if (! lane.primed)
    {
        lane.left.jumpTo (gain * pan.left);
        lane.right.jumpTo (gain * pan.right);
        lane.primed = true;
    }
    else
    {
        lane.left.setTarget (gain * pan.left, rampFrames);
        lane.right.setTarget (gain * pan.right, rampFrames);
    }

    const auto* inLeft = scratch[0];
    const auto* inRight = channels > 1 ? scratch[1] : scratch[0];
    auto* outLeft = submix.getWritePointer (0, offset);
    auto* outRight = submix.getWritePointer (1, offset);
    for (int i = 0; i < count; ++i)
    {
        outLeft[i] += lane.left.next() * inLeft[i];
        outRight[i] += lane.right.next() * inRight[i];
    }
}

void PlaybackEngine::publishState() noexcept
{
    published->write ({ appliedSeq, finishedSeq, finishedCount, transport.frame, transport.playing });
}
} // namespace gc::audio
GC_END_EXACT_FLOAT_COMPARE

// WP5b stubs
namespace gc::audio
{
void PlaybackEngine::setRate (float) {}
void PlaybackEngine::setPitchSemitones (float) {}
void PlaybackEngine::setClickTrack (const std::optional<juce::File>&) {}
void PlaybackEngine::setMetronomeEnabled (bool) {}
void PlaybackEngine::setClickVolume (float) {}
void PlaybackEngine::setCountIn (const std::optional<CountIn>&) {}
void PlaybackEngine::setTakes (const std::map<Uuid, juce::File>&) {}
void PlaybackEngine::setTakeVolumes (const std::map<Uuid, float>&) {}
std::optional<MetronomeBeat> PlaybackEngine::metronomeBeat (const SongAnalysis&) const { return std::nullopt; }
ChordGuide PlaybackEngine::chordGuide (const SongAnalysis&, int) const { return {}; }
std::optional<std::size_t> PlaybackEngine::lyricIndex (const std::vector<Lyrics::Line>&) const { return std::nullopt; }
std::optional<double> PlaybackEngine::songTime (juce::int64) const { return std::nullopt; }
juce::int64 PlaybackEngine::renderClock() const { return 0; }
void PlaybackEngine::setDeviceLatencyFrames (int) {}
} // namespace gc::audio
