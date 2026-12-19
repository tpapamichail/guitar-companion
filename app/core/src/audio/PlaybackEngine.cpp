#include "gc/audio/PlaybackEngine.h"

#include "gc/audio/ClickTrack.h"
#include "gc/audio/LoopCrossfade.h"
#include "gc/audio/PlaybackEngineStretch.h"
#include "gc/export/TimePitchRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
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
        std::shared_ptr<StretchStage> stage; ///< nullptr while the engine is not prepared
    };

    /** The count-in clicks of one play(), played before the song's first frame. */
    struct CountInClip
    {
        juce::AudioBuffer<float> audio; ///< stereo, `lead` frames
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
    std::unique_ptr<detail::CountInClip> countIn;
    std::uint64_t supersededAt = 0; ///< seq of the first request without them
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
    clickFile.reset();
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
    clickFile.reset();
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
    const TransportIntent intent { true, false, expected.frame >= songLength ? 0 : expected.frame };

    // Count-in: the clicks fill [start − lead, start) of the run, before every lane.
    std::unique_ptr<detail::CountInClip> clip;
    const auto target = resolve (latestGraph.get(), {}, intent);
    if (countInSetting && target.playing)
    {
        const auto count = countInSetting->starting (static_cast<double> (target.frame) / songRate);
        const auto lead = count.bpm > 0 && count.beats > 0 ? count.frames (songRate) : 0;
        if (lead > 0 && lead <= std::numeric_limits<int>::max())
        {
            const auto period = 60 / count.bpm;
            std::vector<double> beats;
            std::set<int> downbeats;
            for (int beat = 0; beat < count.beats; ++beat)
            {
                beats.push_back (beat * period);
                if (beat % count.beatsPerBar == 0)
                    downbeats.insert (beat);
            }
            clip = std::make_unique<detail::CountInClip>();
            clip->audio = ClickTrack::buffer (beats, downbeats, count.groups, lead, songRate);
            scheduledCountIn = count;
        }
    }
    publish (intent, std::move (clip));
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

// MARK: - Speed and pitch

void PlaybackEngine::setRate (float rate)
{
    playbackRate = std::clamp (rate, MultitrackPlayerLimits::minRate, MultitrackPlayerLimits::maxRate);
    rateValue.store (playbackRate, std::memory_order_relaxed);
}

void PlaybackEngine::setPitchSemitones (float semitones)
{
    transposition = std::clamp (semitones, MultitrackPlayerLimits::minPitch, MultitrackPlayerLimits::maxPitch);
    pitchValue.store (transposition, std::memory_order_relaxed);
}

// MARK: - Metronome, count-in and takes

void PlaybackEngine::setClickTrack (const std::optional<juce::File>& file)
{
    // The click file is keyed by the beat grid. Reattaching the very same track
    // would restart playback and interrupt a count-in.
    if (file == clickFile)
        return;
    std::shared_ptr<const LaneSource> source;
    if (file)
    {
        source = LaneSource::open (*file);
        if (source->length() != songLength || source->sampleRate() != songRate)
            throw PlayerError (PlayerError::Kind::mismatchedStems, "click track does not match the stems");
    }
    clickFile = file;
    laneSources.erase (LaneId::click());
    laneMixes.erase (LaneId::click());
    if (source != nullptr)
    {
        laneSources[LaneId::click()] = std::move (source);
        laneMixes[LaneId::click()] = std::make_shared<LaneMix>();
    }
    applyClickVolume();
    if (isLoaded())
        publish (makeGraph (laneSources), continuing (expectedTransport().playing));
}

void PlaybackEngine::setMetronomeEnabled (bool enabled)
{
    metronomeOn = enabled;
    applyClickVolume();
}

void PlaybackEngine::setClickVolume (float volume)
{
    clickGain = volume;
    applyClickVolume();
}

void PlaybackEngine::applyClickVolume()
{
    const auto gain = std::max (0.0f, clickGain);
    if (const auto mix = laneMixes.find (LaneId::click()); mix != laneMixes.end())
        mix->second->gain.store (metronomeOn ? gain : 0.0f, std::memory_order_relaxed);
    countInGain.store (gain, std::memory_order_relaxed);
}

void PlaybackEngine::setCountIn (const std::optional<CountIn>& countIn) { countInSetting = countIn; }

void PlaybackEngine::setTakes (const std::map<Uuid, juce::File>& takes)
{
    std::map<LaneId, std::shared_ptr<const LaneSource>> files;
    for (const auto& [id, file] : takes)
    {
        auto source = LaneSource::open (file);
        if (source->length() != songLength || source->sampleRate() != songRate)
            throw PlayerError (PlayerError::Kind::mismatchedStems, "a take does not match the stems");
        files[LaneId::forTake (id)] = std::move (source);
    }
    const auto isTake = [] (const auto& entry) { return entry.first.type == LaneId::Type::take; };
    std::erase_if (laneSources, isTake);
    std::erase_if (laneMixes, isTake);
    for (auto& [id, source] : files)
    {
        laneSources[id] = std::move (source);
        laneMixes[id] = std::make_shared<LaneMix>();
    }
    applyTakeVolumes();
    if (isLoaded())
        publish (makeGraph (laneSources), continuing (expectedTransport().playing));
}

void PlaybackEngine::setTakeVolumes (const std::map<Uuid, float>& volumes)
{
    takeVolumes = volumes;
    applyTakeVolumes();
}

void PlaybackEngine::applyTakeVolumes()
{
    for (const auto& [id, mix] : laneMixes)
    {
        if (id.type != LaneId::Type::take)
            continue;
        const auto volume = takeVolumes.find (id.take);
        mix->gain.store (volume == takeVolumes.end() ? 1.0f : std::max (0.0f, volume->second), std::memory_order_relaxed);
    }
}

// MARK: - Audible clock

PlaybackEngine::Clock PlaybackEngine::clock() const
{
    const auto state = readPublished();
    if (state.appliedSeq == lastRequest.seq)
        return { state.playing, state.start, state.lead, state.anchorRaw, state.anchorSample, state.step, state.rendered };
    // The render thread has not seen the newest request yet: it starts from here.
    const auto expected = expectedTransport();
    const auto lead = expected.playing && lastRequest.countIn != nullptr ? lastRequest.countIn->audio.getNumSamples() : 0;
    const auto step = static_cast<double> (playbackRate) * (preparedRate > 0 ? songRate / preparedRate : 1.0);
    return { expected.playing, expected.frame, lead, static_cast<double> (expected.frame - lead), state.rendered, step, state.rendered };
}

juce::int64 PlaybackEngine::audibleRaw (const Clock& c) const
{
    const auto latency = static_cast<double> (latencyFrames() + deviceLatency) * c.step;
    const auto heard = static_cast<juce::int64> (std::floor (c.raw())) - std::llround (latency);
    return std::max (heard, c.start - c.lead);
}

juce::int64 PlaybackEngine::wrapForClock (const Clock& c, juce::int64 raw) const
{
    return latestGraph != nullptr ? wrap (*latestGraph, c.start, raw) : std::clamp<juce::int64> (raw, 0, songLength);
}

std::optional<MetronomeBeat> PlaybackEngine::metronomeBeat (const SongAnalysis& analysis) const
{
    const auto c = clock();
    if (! c.playing)
        return std::nullopt;
    const auto heard = audibleRaw (c);
    // ClickTrack rounds each onset to its nearest sample.
    if (heard < c.start)
    {
        if (c.lead <= 0 || ! scheduledCountIn)
            return std::nullopt;
        const auto elapsed = heard - c.start + c.lead;
        return MetronomeBeat::at ((static_cast<double> (elapsed) + 0.5) / songRate, scheduledCountIn->bpm,
                                  scheduledCountIn->beatsPerBar, 0, playbackRate, true);
    }
    if (! metronomeOn)
        return std::nullopt;
    return gc::metronomeBeat (analysis, (static_cast<double> (wrapForClock (c, heard)) + 0.5) / songRate, playbackRate);
}

ChordGuide PlaybackEngine::chordGuide (const SongAnalysis& analysis, int transpose) const
{
    const auto c = clock();
    if (! c.playing)
        return gc::chordGuide (analysis, currentTime(), { loopRegion, playbackRate, transpose, 0, false });
    // Follow the sound at the output, including the count-in before a seek
    // position. Apply the latency correction before wrapping the loop.
    const auto heard = audibleRaw (c);
    const auto sinceStart = static_cast<double> (heard - c.start) / songRate;
    const auto time = static_cast<double> (wrapForClock (c, heard)) / songRate;
    const auto countingIn = c.lead > 0;
    return gc::chordGuide (analysis, time,
                           { loopRegion, playbackRate, transpose, countingIn ? std::max (0.0, -sinceStart) : 0.0,
                             countingIn && sinceStart >= 0 && sinceStart < 0.16 * playbackRate });
}

std::optional<std::size_t> PlaybackEngine::lyricIndex (const std::vector<Lyrics::Line>& rows) const
{
    // Round LRC boundaries to the same sample as seek().
    const auto c = clock();
    const auto frame = c.playing ? wrapForClock (c, audibleRaw (c)) : currentFrame();
    return Lyrics::index (rows, (static_cast<double> (frame) + 0.5) / songRate);
}

std::optional<double> PlaybackEngine::songTime (juce::int64 renderSample) const
{
    const auto c = clock();
    if (! c.playing)
        return std::nullopt;
    return (c.anchorRaw + static_cast<double> (renderSample - c.anchorSample) * c.step) / songRate;
}

juce::int64 PlaybackEngine::renderClock() const { return readPublished().rendered; }

void PlaybackEngine::setDeviceLatencyFrames (int frames) { deviceLatency = std::max (0, frames); }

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

juce::int64 PlaybackEngine::wrap (const Graph& target, juce::int64 start, juce::int64 raw) noexcept
{
    if (raw < start)
        return start; // counting in
    if (target.loop && raw >= target.loop->end)
        return target.loop->start + (raw - target.loop->end) % (target.loop->end - target.loop->start);
    return std::min (raw, target.length);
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

std::shared_ptr<detail::StretchStage> PlaybackEngine::currentStage()
{
    if (preparedRate <= 0)
        return nullptr;
    if (stage == nullptr || ! stage->matches (songRate, preparedRate, maxBlockFrames))
        stage = std::make_shared<detail::StretchStage> (songRate, preparedRate, maxBlockFrames);
    return stage;
}

std::unique_ptr<Graph> PlaybackEngine::makeGraph (const std::map<LaneId, std::shared_ptr<const LaneSource>>& sources)
{
    auto result = std::make_unique<Graph>();
    result->sampleRate = songRate;
    result->length = songLength;
    result->stage = currentStage();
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
        retired.push_back ({ std::move (latestGraph), nullptr, seq });
    latestGraph = std::move (next);
    publish (intent);
}

void PlaybackEngine::publish (const TransportIntent& intent, std::unique_ptr<detail::CountInClip> countIn)
{
    const auto seq = lastRequest.seq + 1;
    if (latestCountIn != nullptr)
        retired.push_back ({ nullptr, std::move (latestCountIn), seq });
    latestCountIn = std::move (countIn);
    lastRequest = { seq, latestGraph.get(), latestCountIn.get(), intent };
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
    prepared = false; // the device is stopped while this runs
    preparedRate = deviceSampleRate;
    maxBlockFrames = std::max (1, maximumBlockFrames);
    mixOut.setSize (2, maxBlockFrames);
    limiter.prepare (deviceSampleRate, 2);
    rampFrames = std::max (1, static_cast<int> (std::lround (gainRampSeconds * deviceSampleRate)));
    adoptPendingRequest();
    // Nothing renders now, so the render thread's graph (the latest one) may take
    // the stage for this song rate, device rate and block size directly; the run
    // restarts at its playhead and keeps a count-in that is under way.
    if (latestGraph != nullptr)
        latestGraph->stage = currentStage();
    resyncRun();
    publishState();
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
            output.copyFrom (0, at, mixOut.getReadPointer (0), n, 0.5f);
            output.addFrom (0, at, mixOut.getReadPointer (1), n, 0.5f);
        }
        else
        {
            for (int c = 0; c < outputs; ++c)
            {
                if (c < 2)
                    output.copyFrom (c, at, mixOut, c, 0, n);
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
    // From here on the previous graph and count-in are never touched again.
    startRun (request.countIn);
    publishState();
}

void PlaybackEngine::startRun (const detail::CountInClip* countIn) noexcept
{
    run = {};
    run.start = transport.frame;
    if (transport.playing && countIn != nullptr)
    {
        run.countIn = countIn;
        run.lead = countIn->audio.getNumSamples();
        countInRamp.jumpTo (countInGain.load (std::memory_order_relaxed));
    }
    run.read = run.start - run.lead;
    run.anchorRaw = static_cast<double> (run.read);
    run.anchorSample = rendered;
    const auto ratio = graph != nullptr && graph->stage != nullptr ? graph->stage->ratio() : 1.0;
    run.step = static_cast<double> (rateValue.load (std::memory_order_relaxed)) * ratio;
    // The stretcher (if needed) starts with the first rendered block.
}

void PlaybackEngine::resyncRun() noexcept
{
    const auto playhead = static_cast<juce::int64> (std::floor (playheadAt (rendered)));
    const auto ratio = graph != nullptr && graph->stage != nullptr ? graph->stage->ratio() : 1.0;
    run.read = playhead;
    run.anchorRaw = static_cast<double> (playhead);
    run.anchorSample = rendered;
    run.step = static_cast<double> (rateValue.load (std::memory_order_relaxed)) * ratio;
    run.stretching = false; // a new output seek with the next block
}

double PlaybackEngine::playheadAt (juce::int64 sample) const noexcept
{
    return run.anchorRaw + static_cast<double> (sample - run.anchorSample) * run.step;
}

void PlaybackEngine::beginStretching (float semitones) noexcept
{
    // Output seek: reset, then pre-roll the frames from the playhead so that the
    // stretcher's next output is exactly the playhead's frame (no added latency).
    auto& unit = *graph->stage;
    unit.stretcher.setTransposeSemitones (semitones);
    const auto seekLength = std::min (unit.stretcher.outputSeekLength (run.step), unit.capacity());
    unit.input.clear (0, seekLength);
    renderSong (seekLength, unit.input);
    unit.stretcher.outputSeek (unit.input.getArrayOfReadPointers(), seekLength);
    run.stretching = true;
    run.stretchLead = static_cast<double> (seekLength);
    run.semitones = semitones;
}

void PlaybackEngine::renderBlock (int numFrames) noexcept
{
    adoptPendingRequest();
    mixOut.clear (0, numFrames);
    const auto playing = graph != nullptr && graph->stage != nullptr && transport.playing;
    if (playing)
    {
        for (auto& lane : graph->lanes)
            lane.blockPeak = 0;
        auto& unit = *graph->stage;
        const auto step = static_cast<double> (rateValue.load (std::memory_order_relaxed)) * unit.ratio();
        const auto semitones = pitchValue.load (std::memory_order_relaxed) + unit.compensation();
        if (step != run.step)
        {
            // Re-anchor: the playhead so far stays, it moves at the new step from here.
            run.anchorRaw = playheadAt (rendered);
            run.anchorSample = rendered;
            run.step = step;
        }
        if (! run.stretching && (step != 1.0 || semitones != 0.0f))
            beginStretching (semitones); // until the next request, even back at unity
        if (run.stretching)
        {
            if (semitones != run.semitones)
            {
                unit.stretcher.setTransposeSemitones (semitones);
                run.semitones = semitones;
            }
            // Keep the input the settled lead ahead of the playhead; after a speed
            // change the lead moves there by at most a quarter of the block.
            const auto maxChange = 0.25 * numFrames * step;
            run.stretchLead += std::clamp (unit.settledLead (step) - run.stretchLead, -maxChange, maxChange);
            const auto wanted = static_cast<juce::int64> (std::floor (playheadAt (rendered + numFrames) + run.stretchLead));
            const auto inputFrames = static_cast<int> (std::clamp<juce::int64> (wanted - run.read, 0, unit.capacity()));
            unit.input.clear (0, inputFrames);
            renderSong (inputFrames, unit.input);
            unit.stretcher.process (unit.input.getArrayOfReadPointers(), inputFrames, mixOut.getArrayOfWritePointers(),
                                     numFrames);
        }
        else
        {
            renderSong (numFrames, mixOut); // step 1: the playhead is the read position
        }
    }
    rendered += numFrames;
    if (playing)
    {
        const auto playhead = static_cast<juce::int64> (std::floor (playheadAt (rendered)));
        if (! graph->loop && playhead >= graph->length)
        {
            transport = { false, graph->length };
            ++finishedCount;
            finishedSeq = appliedSeq;
        }
        else
        {
            transport.frame = wrap (*graph, run.start, playhead);
        }
        for (auto& lane : graph->lanes)
            if (lane.meter != nullptr)
                lane.meter->storePeak (lane.blockPeak);
    }

    // Master volume, then clip protection.
    masterRamp.setTarget (masterGain.load (std::memory_order_relaxed), rampFrames);
    if (! (masterRamp.isSteady() && masterRamp.current == 1.0f))
    {
        auto* left = mixOut.getWritePointer (0);
        auto* right = mixOut.getWritePointer (1);
        for (int i = 0; i < numFrames; ++i)
        {
            const auto gain = masterRamp.next();
            left[i] *= gain;
            right[i] *= gain;
        }
    }
    limiter.process (mixOut.getArrayOfWritePointers(), 2, numFrames);
    publishState();
}

void PlaybackEngine::renderSong (int numFrames, juce::AudioBuffer<float>& destination) noexcept
{
    // Every lane renders the same frames [frame, frame + count) into the same
    // offset of the submix: alignment holds by construction.
    int offset = 0;
    while (offset < numFrames)
    {
        const auto remaining = numFrames - offset;
        if (run.read < run.start)
        {
            // Count-in clicks before the song's first frame.
            const auto count = static_cast<int> (std::min<juce::int64> (remaining, run.start - run.read));
            if (run.countIn != nullptr)
            {
                const auto from = static_cast<int> (run.read - (run.start - run.lead));
                countInRamp.setTarget (countInGain.load (std::memory_order_relaxed), rampFrames);
                const auto* inLeft = run.countIn->audio.getReadPointer (0, from);
                const auto* inRight = run.countIn->audio.getReadPointer (1, from);
                auto* outLeft = destination.getWritePointer (0, offset);
                auto* outRight = destination.getWritePointer (1, offset);
                for (int i = 0; i < count; ++i)
                {
                    const auto gain = countInRamp.next();
                    outLeft[i] += gain * inLeft[i];
                    outRight[i] += gain * inRight[i];
                }
            }
            run.read += count;
            offset += count;
            continue;
        }
        const auto frame = wrap (*graph, run.start, run.read);
        const auto end = graph->loop ? graph->loop->end : graph->length;
        if (frame >= end)
        {
            run.read += remaining; // past the end of the song: silence
            break;
        }
        const auto count = static_cast<int> (std::min<juce::int64> (remaining, end - frame));
        for (auto& lane : graph->lanes)
            renderLane (lane, frame, count, offset, destination);
        run.read += count;
        offset += count;
    }
}

void PlaybackEngine::renderLane (GraphLane& lane, juce::int64 frame, int count, int offset,
                                 juce::AudioBuffer<float>& destination) noexcept
{
    const auto channels = lane.source->numChannels();
    auto* const* scratch = graph->stage->lanes.getArrayOfWritePointers();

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
    auto* outLeft = destination.getWritePointer (0, offset);
    auto* outRight = destination.getWritePointer (1, offset);
    for (int i = 0; i < count; ++i)
    {
        outLeft[i] += lane.left.next() * inLeft[i];
        outRight[i] += lane.right.next() * inRight[i];
    }
}

void PlaybackEngine::publishState() noexcept
{
    published->write ({ appliedSeq, finishedSeq, finishedCount, transport.frame, transport.playing, run.start, run.lead,
                        run.anchorSample, run.anchorRaw, run.step, rendered });
}
} // namespace gc::audio
GC_END_EXACT_FLOAT_COMPARE
