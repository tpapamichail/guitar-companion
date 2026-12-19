#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gc
{
class LyricsSearchError : public std::runtime_error
{
public:
    enum class Kind
    {
        /** A search is running or LRCLIB asked to wait; try again later. */
        throttled,
        /** Offline, an HTTP error or an unreadable response. */
        unavailable
    };

    explicit LyricsSearchError (Kind kind);
    Kind kind() const { return errorKind; }

private:
    Kind errorKind;
};

/** One HTTP GET to LRCLIB. */
struct LyricsRequest
{
    /** Absolute URL with a percent-encoded query. */
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    int timeoutMs = 15'000;
};

struct LyricsResponse
{
    int statusCode = 0;
    /** Response headers (names compared case-insensitively). */
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
};

/** LRCLIB lookup (port of Swift `LyricsSearch`). User-initiated only; the
    duration is used locally to rank recordings and never sent.

    The HTTP transport is injected so tests never reach the network; the app
    uses `httpTransport()` (JUCE `URL`). Thread-safe: one search at a time,
    and requests are spaced as LRCLIB asks (`429` + `Retry-After`). */
class LyricsSearch
{
public:
    struct Match
    {
        std::int64_t id = 0;
        std::string title;
        std::string artist;
        double duration = 0;
        std::string text;
        bool isSynced = false;
    };

    /** Performs the request; throws any std::exception when it cannot. */
    using Transport = std::function<LyricsResponse (const LyricsRequest&)>;
    using Clock = std::function<std::chrono::steady_clock::time_point()>;
    /** A factor in 1…1.3 that spreads retries after a `429`. */
    using Jitter = std::function<double()>;

    explicit LyricsSearch (Transport transport, std::string appVersion = "0.1.0", Clock clock = {}, Jitter jitter = {});

    /** The JUCE `URL` transport (HTTPS; libcurl on Linux). */
    static Transport httpTransport();

    /** `https://lrclib.net/api/search?track_name=…[&artist_name=…]` with every
        reserved character (including `+`) percent-encoded; a blank artist is
        omitted. */
    static LyricsRequest request (std::string_view title, std::string_view artist, std::string_view appVersion = "0.1.0");

    /** Parses an LRCLIB search response: skips instrumentals and empty
        lyrics, prefers synced lyrics, and ranks recordings within two seconds
        of `duration` first, then synced ones, then by length difference.
        @throws LyricsSearchError (unavailable) for malformed JSON. */
    static std::vector<Match> matches (std::string_view body, double duration);

    /** @throws LyricsSearchError */
    std::vector<Match> search (std::string_view title, std::string_view artist, double duration);

private:
    Transport transport;
    std::string appVersion;
    Clock clock;
    Jitter jitter;
    std::mutex mutex;
    bool busy = false;
    std::chrono::steady_clock::time_point nextRequest {};
};
} // namespace gc
