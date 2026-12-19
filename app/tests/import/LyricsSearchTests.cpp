// Port of the LRCLIB parts of LyricsTests.swift (`searchEscapesMetadataAndOmitsUnknownArtist`,
// `ranksSyncedMatchesNearRecordingLengthAndSkipsInstrumentals`) plus the throttling of
// `LyricsSearch.search`. Every test uses a fake transport: no network.
#include <catch2/catch_test_macros.hpp>

#include "gc/import/LyricsSearch.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using gc::LyricsRequest;
using gc::LyricsResponse;
using gc::LyricsSearch;
using gc::LyricsSearchError;
using namespace std::chrono_literals;

namespace
{
const char* const response = R"([
  {"id":1,"trackName":"A","artistName":"B","duration":180,"plainLyrics":"Hello"},
  {"id":2,"trackName":"A","artistName":"B","duration":270,"syncedLyrics":"[00:01]Long"},
  {"id":3,"trackName":"A","artistName":"B","duration":181,"syncedLyrics":"[00:02]Hi","plainLyrics":"Hi"},
  {"id":4,"trackName":"A","artistName":"B","duration":180,"instrumental":true},
  {"id":5,"trackName":"A","artistName":"B","duration":180,"syncedLyrics":" ","plainLyrics":null}
])";

std::vector<std::pair<std::string, std::string>> queryItems (const std::string& url)
{
    const juce::URL parsed (url);
    std::vector<std::pair<std::string, std::string>> items;
    for (int i = 0; i < parsed.getParameterNames().size(); ++i)
        items.emplace_back (parsed.getParameterNames()[i].toStdString(), parsed.getParameterValues()[i].toStdString());
    return items;
}

/** A controllable clock and a transport that records requests. */
struct Fake
{
    std::chrono::steady_clock::time_point now { std::chrono::steady_clock::time_point {} + 1000s };
    std::vector<LyricsRequest> requests;
    LyricsResponse next { 200, {}, "[]" };
    std::function<void()> during;

    LyricsSearch make()
    {
        return LyricsSearch (
            [this] (const LyricsRequest& r)
            {
                requests.push_back (r);
                if (during)
                    during();
                return next;
            },
            "1.2.3", [this] { return now; }, [] { return 1.0; });
    }
};

std::optional<LyricsSearchError::Kind> failure (LyricsSearch& search)
{
    try
    {
        search.search ("A", "B", 180);
    }
    catch (const LyricsSearchError& error)
    {
        return error.kind();
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("LyricsSearch: escapes metadata and omits an unknown artist", "[import][lyricssearch]")
{
    const auto request = LyricsSearch::request ("A+B & Γ?", "  ");
    const juce::URL url (request.url);
    CHECK (url.getDomain() == "lrclib.net");
    CHECK (url.getSubPath() == "api/search");
    CHECK (request.url.rfind ("https://", 0) == 0);
    CHECK (request.url.find ("%2B") != std::string::npos);
    CHECK (queryItems (request.url) == std::vector<std::pair<std::string, std::string>> { { "track_name", "A+B & Γ?" } });
}

TEST_CASE ("LyricsSearch: sends the artist, a user agent and a timeout", "[import][lyricssearch]")
{
    const auto request = LyricsSearch::request ("Song", " Band = 1 ", "2.0");
    CHECK (queryItems (request.url)
           == std::vector<std::pair<std::string, std::string>> { { "track_name", "Song" }, { "artist_name", "Band = 1" } });
    CHECK (request.headers
           == std::vector<std::pair<std::string, std::string>> {
               { "User-Agent", "Guitar Companion v2.0 (https://github.com/tpapamichail/guitar-companion)" } });
    CHECK (request.timeoutMs == 15'000);
}

TEST_CASE ("LyricsSearch: ranks synced matches near the recording length and skips instrumentals", "[import][lyricssearch]")
{
    const auto results = LyricsSearch::matches (response, 180);
    REQUIRE (results.size() == 3);
    CHECK (results[0].id == 3);
    CHECK (results[1].id == 1);
    CHECK (results[2].id == 2);
    CHECK (results[0].text == "[00:02]Hi");
    CHECK (results[0].isSynced);
    CHECK (results[1].text == "Hello");
    CHECK_FALSE (results[1].isSynced);
    CHECK (results[0].title == "A");
    CHECK (results[0].artist == "B");
    CHECK (results[0].duration == 181);
}

TEST_CASE ("LyricsSearch: a malformed response is unavailable", "[import][lyricssearch]")
{
    for (const auto* body : { "", "{}", "[{\"id\":1}]", "[{\"id\":\"x\",\"trackName\":\"A\",\"artistName\":\"B\",\"duration\":1}]" })
    {
        INFO (body);
        try
        {
            LyricsSearch::matches (body, 0);
            FAIL ("expected an error");
        }
        catch (const LyricsSearchError& error)
        {
            CHECK (error.kind() == LyricsSearchError::Kind::unavailable);
        }
    }
}

TEST_CASE ("LyricsSearch: search sends the request through the transport", "[import][lyricssearch]")
{
    Fake fake;
    fake.next.body = response;
    auto search = fake.make();
    const auto results = search.search ("A", "B", 180);
    REQUIRE (fake.requests.size() == 1);
    CHECK (fake.requests[0].url == LyricsSearch::request ("A", "B", "1.2.3").url);
    CHECK (fake.requests[0].headers == LyricsSearch::request ("A", "B", "1.2.3").headers);
    REQUIRE (results.size() == 3);
    CHECK (results[0].id == 3);
}

TEST_CASE ("LyricsSearch: HTTP errors and transport failures are unavailable", "[import][lyricssearch]")
{
    Fake fake;
    auto search = fake.make();
    fake.next = { 500, {}, "oops" };
    CHECK (failure (search) == LyricsSearchError::Kind::unavailable);
    fake.now += 1s;
    fake.during = [] { throw std::runtime_error ("offline"); };
    CHECK (failure (search) == LyricsSearchError::Kind::unavailable);
    // A failed request leaves the search usable.
    fake.now += 1s;
    fake.during = nullptr;
    fake.next = { 200, {}, "[]" };
    CHECK (search.search ("A", "B", 180).empty());
}

TEST_CASE ("LyricsSearch: requests are spaced and a running search throttles", "[import][lyricssearch]")
{
    Fake fake;
    auto search = fake.make();
    CHECK (search.search ("A", "B", 180).empty());
    fake.now += 200ms;
    CHECK (failure (search) == LyricsSearchError::Kind::throttled);
    CHECK (fake.requests.size() == 1);
    fake.now += 100ms;
    CHECK (search.search ("A", "B", 180).empty());
    CHECK (fake.requests.size() == 2);

    fake.now += 1s;
    std::optional<LyricsSearchError::Kind> nested;
    fake.during = [&] { nested = failure (search); };
    CHECK (search.search ("A", "B", 180).empty());
    CHECK (nested == LyricsSearchError::Kind::throttled);
    CHECK (fake.requests.size() == 3);
}

TEST_CASE ("LyricsSearch: honours Retry-After when rate limited", "[import][lyricssearch]")
{
    Fake fake;
    auto search = fake.make();
    fake.next = { 429, { { "retry-after", "10" } }, "" };
    CHECK (failure (search) == LyricsSearchError::Kind::throttled);
    fake.next = { 200, {}, "[]" };
    fake.now += 9900ms;
    CHECK (failure (search) == LyricsSearchError::Kind::throttled);
    CHECK (fake.requests.size() == 1);
    fake.now += 200ms;
    CHECK (search.search ("A", "B", 180).empty());

    // Without a usable Retry-After LRCLIB gets a minute.
    fake.now += 1s;
    fake.next = { 429, { { "Retry-After", "soon" } }, "" };
    CHECK (failure (search) == LyricsSearchError::Kind::throttled);
    fake.next = { 200, {}, "[]" };
    fake.now += 59s;
    CHECK (failure (search) == LyricsSearchError::Kind::throttled);
    fake.now += 2s;
    CHECK (search.search ("A", "B", 180).empty());
}
