#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace gc::studio
{
/** A guitar input the session opens and closes (WP9's AudioHost provides it;
    tests use a fake). Called on the message thread. */
class SessionInput
{
public:
    virtual ~SessionInput() = default;
    /** Starts monitoring. @throws on failure. */
    virtual void start() = 0;
    virtual void stop() = 0;
    /** Stops feeding a take recorder. */
    virtual void detachCapture() = 0;
    /** Stops feeding the tuner. */
    virtual void detachTuner() = 0;
};

/** Port of GuitarInputSession: an input opened for a take lives only until that
    take ends; an explicit (manual) Guitar Input session also serves the tuner
    and monitoring between takes.

    Opening may wait (microphone permission, a plug-in), so it has two halves:
    beginOpen() hands out a token, completeOpen() starts the prepared input only
    if no endTake()/close() happened in between. open() runs both with a
    synchronous prepare. Message thread only. */
class InputSession
{
public:
    enum class Purpose
    {
        manual,
        take
    };

    struct Request
    {
        /** The input already open (reuse it; nothing to prepare). */
        std::shared_ptr<SessionInput> existing;
        /** Set when the caller should prepare an input and call completeOpen/failOpen. */
        std::optional<std::uint64_t> token;
    };

    /** Neither field set: another open is pending. */
    Request beginOpen (Purpose purpose);
    /** Starts and keeps `prepared` unless the request went stale or `prepared` is null
        (denied); returns it, or nullptr. When start() throws, nothing stays pending and
        the exception propagates. */
    std::shared_ptr<SessionInput> completeOpen (std::uint64_t token, std::shared_ptr<SessionInput> prepared);
    /** Preparing failed: clears the pending request if it is still current. */
    void failOpen (std::uint64_t token);

    /** Swift's open(for:prepare:). Exceptions from `prepare` or start() propagate. */
    std::shared_ptr<SessionInput> open (Purpose purpose, const std::function<std::shared_ptr<SessionInput>()>& prepare);

    std::shared_ptr<SessionInput> input() const { return current; }
    bool isManual() const;
    bool isOpeningForTake() const;

    /** A take ended: closes an input opened for it; a manual input stays open but stops recording. */
    void endTake();
    void close();

private:
    std::shared_ptr<SessionInput> current;
    std::optional<Purpose> purpose;
    std::uint64_t generation = 0;
};
} // namespace gc::studio
