#pragma once

#include "gc/analysis/ChordGuide.h"
#include "gc/analysis/CountIn.h"
#include "gc/analysis/Lyrics.h"
#include "gc/analysis/MetronomeBeat.h"
#include "gc/audio/Lane.h"
#include "gc/audio/Limiter.h"
#include "gc/audio/StemMeter.h"
#include "gc/domain/LoopRegion.h"
#include "gc/domain/MixerState.h"
#include "gc/domain/StemKind.h"
#include "gc/support/Uuid.h"
#include "gc/support/Warnings.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace gc::audio
{
/** Errors of PlaybackEngine (port of PlayerError). what() is the Swift errorDescription. */
class PlayerError : public std::runtime_error
{
public:
    enum class Kind
    {
        noStems,
        mismatchedStems,
        unreadable ///< new: AVAudioFile threw its own error for this
    };

    PlayerError (Kind kind, const std::string& detail = {});

    Kind kind() const noexcept { return errorKind; }
    const std::string& detail() const noexcept { return errorDetail; }

private:
    Kind errorKind;
    std::string errorDetail;
};

GC_BEGIN_EXACT_FLOAT_COMPARE
namespace detail
{
    struct Graph;
    struct GraphLane;
    struct CountInClip;
    class StretchStage;

    /** A linear gain change over a fixed number of frames (render thread). */
    struct Ramp
    {
        float current = 1, target = 1, step = 0;
        int remaining = 0;

        void jumpTo (float value) noexcept
        {
            current = target = value;
            remaining = 0;
        }

        void setTarget (float value, int frames) noexcept
        {
            if (value == target)
                return;
            target = value;
            remaining = frames > 0 ? frames : 1;
            step = (target - current) / static_cast<float> (remaining);
        }

        float next() noexcept
        {
            if (remaining > 0 && --remaining == 0)
                current = target;
            else if (remaining > 0)
                current += step;
            return current;
        }

        bool isSteady() const noexcept { return remaining == 0; }
    };
} // namespace detail
GC_END_EXACT_FLOAT_COMPARE

/** Sample-accurate multitrack playback (port of MultitrackPlayer).

    Chain, all inside one render callback: every lane (stems, then the metronome
    click, then recorded takes) is read at one shared frame index → gain/pan →
    submix (with the count-in clicks before the song) → the single Stretcher
    (speed, transpose and song-to-device rate) → master volume → Limiter →
    output. Lanes cannot drift apart: they are never started, paused or
    scheduled individually (ARCHITECTURE decision 9). A loop wraps the shared
    index from B to A inside the callback, with a precomputed 15 ms equal-power
    tail per lane (decision 14). The position advances only through rendered
    frames and survives a device restart (decision 16).

    Speed and pitch (decision 13). The stretcher sits after the submix and is
    bypassed (bit-exact) only at speed 1, pitch 0 and a device running at the
    song's rate. Every transport request (play, seek, loop or lane change)
    restarts it with Signalsmith's output seek (reset plus pre-roll), so its
    output starts exactly at the playhead and it adds no latency. The playhead
    advances by output frames × step (step = speed · song rate / device rate),
    re-anchored whenever the speed changes; the input is fed so that the
    stretcher stays its settled lead ahead of the playhead. The audible frame is
    the playhead minus (latencyFrames() + device latency) × step.

    Threads. Every method not marked "render thread" belongs to the message
    thread, including prepareToPlay() and releaseResources() (JUCE's
    AudioDeviceManager calls audioDeviceAboutToStart/Stopped there). The render
    thread never allocates, locks or frees: the message thread publishes an
    immutable lane graph plus the wanted transport state through a seqlock, the
    render thread adopts the newest one at the start of a block and publishes its
    position back the same way; graphs are freed on the message thread once the
    render thread has moved past them. While the engine is not prepared, the
    message thread applies its own requests. */
class PlaybackEngine
{
public:
    /** Block size of renderOffline() (AVAudioEngine manual rendering in the Swift tests). */
    static constexpr int offlineBlockFrames = 4096;
    /** Length of a gain change (fader, mute, solo, pan, master). */
    static constexpr double gainRampSeconds = 0.005;

    PlaybackEngine();
    ~PlaybackEngine();
    PlaybackEngine (const PlaybackEngine&) = delete;
    PlaybackEngine& operator= (const PlaybackEngine&) = delete;

    // MARK: Loading

    /** All stems must share the sample rate and length. Stops playback and resets the
        position, the mixer (unity, centre) and keeps the loop setting.
        @throws PlayerError (the engine keeps its previous stems then). */
    void load (const std::map<StemKind, juce::File>& stems);
    void unload();
    bool isLoaded() const noexcept;

    /** Plays `file` for a loaded stem from now on, keeping the position and alignment. */
    void replaceStem (StemKind kind, const juce::File& file);
    /** Validates every file first (loaded stem, same length, rate and channel count),
        then swaps them all at once. @throws PlayerError. */
    void replaceStems (const std::map<StemKind, juce::File>& stems);

    std::vector<StemKind> stems() const;
    double duration() const noexcept;
    double sampleRate() const noexcept;
    /** Length of the stems in frames. */
    juce::int64 length() const noexcept;

    // MARK: Mixer

    void apply (const MixerState& state);
    const MixerState& mixer() const noexcept { return mixerState; }
    /** Peak of the stem after its fader, before master volume and limiting; 0 when stopped. */
    float meterLevel (StemKind kind) const;

    // MARK: Transport

    void play();
    void pause();
    void stop();
    void seek (double seconds);

    /** The A–B loop. Changing it while playing restarts from the playhead, which jumps
        to A when it is outside the new loop. */
    void setLoop (const std::optional<LoopRegion>& loop);
    const std::optional<LoopRegion>& loop() const noexcept { return loopRegion; }

    bool isPlaying() const;
    /** True while an A–B loop is being played. */
    bool isLooping() const;
    double currentTime() const;
    /** The song frame the next rendered block starts from (wrapped into the loop). */
    juce::int64 currentFrame() const;

    // MARK: Speed and pitch

    /** Playback speed (1 = original) without changing pitch, clamped to
        MultitrackPlayerLimits (0.5…1.5). Applies smoothly while playing. */
    void setRate (float rate);
    float rate() const noexcept { return playbackRate; }
    /** Transposition in semitones without changing tempo, clamped to ±12. */
    void setPitchSemitones (float semitones);
    float pitchSemitones() const noexcept { return transposition; }

    // MARK: Metronome and count-in

    /** Adds (or with nullopt removes) a click track lane the length of the stems.
        Setting the file that is already playing changes nothing (a count-in keeps going).
        @throws PlayerError (mismatchedStems) when it does not match the stems. */
    void setClickTrack (const std::optional<juce::File>& file);
    void setMetronomeEnabled (bool enabled);
    bool metronomeEnabled() const noexcept { return metronomeOn; }
    /** Gain of the click lane (while the metronome is on) and of the count-in. */
    void setClickVolume (float volume);
    float clickVolume() const noexcept { return clickGain; }
    /** Beats counted in before playback starts (nullopt = none). play() schedules
        `countIn.starting(start time)`, so a beat map gives the loop-entry tempo. */
    void setCountIn (const std::optional<CountIn>& countIn);
    const std::optional<CountIn>& countIn() const noexcept { return countInSetting; }

    // MARK: Takes

    /** Replaces the recorded takes (song-length files played as lanes, decision 22).
        @throws PlayerError (mismatchedStems) when a file does not match the stems'
        length and rate; the previous takes stay then. */
    void setTakes (const std::map<Uuid, juce::File>& takes);
    /** Per-take gain (0 mutes). Takes without an entry play at 1. */
    void setTakeVolumes (const std::map<Uuid, float>& volumes);

    // MARK: Audible clock

    /** The click lit for what is heard now: a count-in beat, or the song's grid while
        the metronome is on; nullopt when stopped. */
    std::optional<MetronomeBeat> metronomeBeat (const SongAnalysis& analysis) const;
    /** The chord guide for what is heard now, including a running count-in. */
    ChordGuide chordGuide (const SongAnalysis& analysis, int transpose) const;
    /** The lyric row heard now (seek positions round like seek()). */
    std::optional<std::size_t> lyricIndex (const std::vector<Lyrics::Line>& rows) const;
    /** Song time (s) rendered at output sample `renderSample` of the render clock;
        negative during a count-in, not wrapped for loops, nullopt when stopped. */
    std::optional<double> songTime (juce::int64 renderSample) const;
    /** Frames render() has produced since construction (the render clock). */
    juce::int64 renderClock() const;
    /** Output latency of the device in device frames (set by the audio host). */
    void setDeviceLatencyFrames (int frames);

    /** Called from dispatchNotifications() when playback reached the end of the song. */
    std::function<void()> onPlaybackFinished;
    /** Delivers notifications from the render thread (call from a message-thread timer). */
    void dispatchNotifications();

    // MARK: Device

    /** Allocates the render buffers (and the stretcher for this song and device
        rate). The device may run at any rate: the stretcher converts the song's rate.
        The transport is kept: after a device restart playback resumes from the same
        frame. Message thread. */
    void prepareToPlay (double deviceSampleRate, int maximumBlockFrames);
    /** The device stopped. Keeps the transport. Message thread. */
    void releaseResources();
    bool isPrepared() const noexcept { return prepared; }

    /** Render thread: fills channels 0 and 1 of `output` (mono outputs get the average,
        extra channels silence). Any block size works; long blocks are split internally. */
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept;

    /** Device frames from the playhead to it leaving render() (the limiter look-ahead;
        the stretcher adds none, its output seek aligns it with the playhead). */
    int latencyFrames() const noexcept;

    /** Test hook (renderOffline in Swift): renders trunc(seconds · rate) frames at the
        song's rate in blocks of offlineBlockFrames, preparing the engine if needed. */
    juce::AudioBuffer<float> renderOffline (double seconds);

private:
    struct TransportState
    {
        bool playing = false;
        juce::int64 frame = 0;
    };

    /** What the message thread wants; `fromCurrent` continues from the render thread's frame. */
    struct TransportIntent
    {
        bool playing = false;
        bool fromCurrent = false;
        juce::int64 frame = 0;
    };

    struct Request
    {
        std::uint64_t seq = 0;
        detail::Graph* graph = nullptr;
        const detail::CountInClip* countIn = nullptr; ///< only on a play() with a count-in
        TransportIntent intent;
    };

    struct Published
    {
        std::uint64_t appliedSeq = 0;
        std::uint64_t finishedSeq = 0;
        std::uint64_t finishedCount = 0;
        juce::int64 frame = 0;
        bool playing = false;
        juce::int64 start = 0, lead = 0;
        juce::int64 anchorSample = 0;
        double anchorRaw = 0, step = 1;
        juce::int64 rendered = 0;
    };

    /** One uninterrupted stretch of playback, from one adopted request to the next
        (render thread). Positions are "raw": song frames counted on from `start`
        without loop wrapping, so the count-in is [start − lead, start). */
    struct Run
    {
        juce::int64 start = 0, lead = 0;
        juce::int64 read = 0; ///< raw position of the next frame the lanes render
        double anchorRaw = 0; ///< playhead (raw) at render clock `anchorSample`
        juce::int64 anchorSample = 0;
        double step = 1; ///< song frames per output frame
        bool stretching = false;
        double stretchLead = 0; ///< input frames the stretcher reads ahead of the playhead
        float semitones = 0; ///< transposition the stretcher applies
        const detail::CountInClip* countIn = nullptr;
    };

    /** The message thread's view of the render thread's run (or of the pending request). */
    struct Clock
    {
        bool playing = false;
        juce::int64 start = 0, lead = 0;
        double anchorRaw = 0;
        juce::int64 anchorSample = 0;
        double step = 1;
        juce::int64 rendered = 0;

        double raw() const { return anchorRaw + static_cast<double> (rendered - anchorSample) * step; }
    };

    template <typename T>
    class SeqLock;

    static TransportState resolve (const detail::Graph* graph, TransportState current, const TransportIntent& intent);
    /** Song frame of raw position `raw` of a run starting at `start`. */
    static juce::int64 wrap (const detail::Graph& graph, juce::int64 start, juce::int64 raw) noexcept;

    // Message thread
    Published readPublished() const;
    TransportState expectedTransport() const;
    TransportIntent continuing (bool playing) const;
    void publish (std::unique_ptr<detail::Graph> graph, const TransportIntent& intent);
    void publish (const TransportIntent& intent, std::unique_ptr<detail::CountInClip> countIn = nullptr);
    std::unique_ptr<detail::Graph> makeGraph (const std::map<LaneId, std::shared_ptr<const LaneSource>>& sources);
    std::shared_ptr<detail::StretchStage> currentStage();
    void collectGarbage();
    void applyClickVolume();
    void applyTakeVolumes();
    Clock clock() const;
    /** Raw frame heard now: the playhead minus the output latency, not before the run's start. */
    juce::int64 audibleRaw (const Clock& clock) const;
    juce::int64 wrapForClock (const Clock& clock, juce::int64 raw) const;

    // Render thread (or the message thread while not prepared)
    void adoptPendingRequest() noexcept;
    void startRun (const detail::CountInClip* countIn) noexcept;
    /** Restarts the stretcher at the run's playhead (after a device change). */
    void resyncRun() noexcept;
    double playheadAt (juce::int64 sample) const noexcept;
    void beginStretching (float semitones) noexcept;
    void renderBlock (int numFrames) noexcept;
    void renderSong (int numFrames, juce::AudioBuffer<float>& destination) noexcept;
    void renderLane (detail::GraphLane& lane, juce::int64 frame, int count, int offset,
                     juce::AudioBuffer<float>& destination) noexcept;
    void publishState() noexcept;

    // Message-thread state
    std::map<LaneId, std::shared_ptr<const LaneSource>> laneSources;
    std::map<LaneId, std::shared_ptr<LaneMix>> laneMixes;
    std::map<StemKind, std::shared_ptr<StemMeter>> meters;
    MixerState mixerState;
    std::optional<LoopRegion> loopRegion;
    float playbackRate = 1, transposition = 0;
    bool metronomeOn = false;
    float clickGain = 0.8f;
    std::optional<CountIn> countInSetting;
    /** The count-in of the last play() that scheduled one (for the visual click). */
    std::optional<CountIn> scheduledCountIn;
    std::optional<juce::File> clickFile;
    std::map<Uuid, float> takeVolumes;
    int deviceLatency = 0;
    double songRate = 44100;
    juce::int64 songLength = 0;
    std::unique_ptr<detail::Graph> latestGraph;
    std::unique_ptr<detail::CountInClip> latestCountIn;
    std::shared_ptr<detail::StretchStage> stage;
    struct Retired;
    std::vector<Retired> retired;
    Request lastRequest;
    std::uint64_t seenFinishedCount = 0;
    bool prepared = false;
    double preparedRate = 0;
    int maxBlockFrames = 0;

    // Shared
    std::unique_ptr<SeqLock<Request>> requests;
    std::unique_ptr<SeqLock<Published>> published;
    std::atomic<float> masterGain { 1.0f };
    std::atomic<float> rateValue { 1.0f }, pitchValue { 0.0f }, countInGain { 0.8f };

    // Render-thread state
    detail::Graph* graph = nullptr;
    std::uint64_t appliedSeq = 0;
    TransportState transport;
    Run run;
    juce::int64 rendered = 0;
    std::uint64_t finishedCount = 0, finishedSeq = 0;
    detail::Ramp masterRamp, countInRamp;
    int rampFrames = 1;
    juce::AudioBuffer<float> mixOut;
    Limiter limiter;
};
} // namespace gc::audio
