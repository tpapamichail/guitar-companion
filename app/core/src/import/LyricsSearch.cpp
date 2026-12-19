#include "gc/import/LyricsSearch.h"

#include "gc/analysis/Lyrics.h"
#include "gc/support/TextFold.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <random>

namespace gc
{
LyricsSearchError::LyricsSearchError (Kind kind)
    : std::runtime_error (kind == Kind::throttled ? "lyrics search throttled" : "lyrics search unavailable"),
      errorKind (kind)
{
}

namespace
{
/** RFC 3986 percent-encoding of everything but the unreserved characters. */
std::string percentEncoded (std::string_view text)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (const auto byte : text)
    {
        const auto c = static_cast<unsigned char> (byte);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_'
            || c == '~')
        {
            result += static_cast<char> (c);
        }
        else
        {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 0x0F];
        }
    }
    return result;
}

std::optional<std::string> header (const LyricsResponse& response, std::string_view name)
{
    for (const auto& [key, value] : response.headers)
        if (juce::String (key).equalsIgnoreCase (juce::String (std::string (name))))
            return value;
    return std::nullopt;
}

/** Swift `Double(String)`: the whole string must be a number. */
std::optional<double> parseDouble (const std::string& text)
{
    if (text.empty() || std::isspace (static_cast<unsigned char> (text.front())))
        return std::nullopt;
    try
    {
        std::size_t used = 0;
        const auto value = std::stod (text, &used);
        if (used == text.size())
            return value;
    }
    catch (const std::exception&)
    {
    }
    return std::nullopt;
}

double randomJitter()
{
    thread_local std::mt19937 engine { std::random_device {}() };
    return std::uniform_real_distribution<double> (1.0, 1.3) (engine);
}

std::string optionalText (const nlohmann::json& record, const char* key)
{
    const auto found = record.find (key);
    if (found == record.end() || found->is_null())
        return {};
    if (! found->is_string())
        throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
    return text::trimWhitespace (found->get<std::string>());
}

const nlohmann::json& required (const nlohmann::json& record, const char* key)
{
    const auto found = record.find (key);
    if (found == record.end())
        throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
    return *found;
}
} // namespace

LyricsSearch::LyricsSearch (Transport t, std::string version, Clock c, Jitter j)
    : transport (std::move (t)), appVersion (std::move (version)), clock (std::move (c)), jitter (std::move (j))
{
    if (! clock)
        clock = [] { return std::chrono::steady_clock::now(); };
    if (! jitter)
        jitter = randomJitter;
}

LyricsSearch::Transport LyricsSearch::httpTransport()
{
    return [] (const LyricsRequest& request)
    {
        juce::String headers;
        for (const auto& [name, value] : request.headers)
            headers << juce::String (name) << ": " << juce::String (value) << "\r\n";
        int status = 0;
        juce::StringPairArray responseHeaders;
        const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                 .withExtraHeaders (headers)
                                 .withConnectionTimeoutMs (request.timeoutMs)
                                 .withResponseHeaders (&responseHeaders)
                                 .withStatusCode (&status);
        const auto stream = juce::URL::createWithoutParsing (juce::String (request.url)).createInputStream (options);
        if (stream == nullptr && status == 0)
            throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
        LyricsResponse response;
        response.statusCode = status;
        for (int i = 0; i < responseHeaders.size(); ++i)
            response.headers.emplace_back (responseHeaders.getAllKeys()[i].toStdString(),
                                           responseHeaders.getAllValues()[i].toStdString());
        if (stream != nullptr)
        {
            juce::MemoryBlock body;
            stream->readIntoMemoryBlock (body);
            response.body = body.toString().toStdString();
        }
        return response;
    };
}

LyricsRequest LyricsSearch::request (std::string_view title, std::string_view artist, std::string_view version)
{
    LyricsRequest request;
    request.url = "https://lrclib.net/api/search?track_name=" + percentEncoded (title);
    if (const auto name = text::trimWhitespace (artist); ! name.empty())
        request.url += "&artist_name=" + percentEncoded (name);
    request.headers.emplace_back ("User-Agent", "Guitar Companion v" + std::string (version)
                                                    + " (https://github.com/tpapamichail/guitar-companion)");
    return request;
}

std::vector<LyricsSearch::Match> LyricsSearch::matches (std::string_view body, double duration)
{
    std::vector<Match> result;
    try
    {
        const auto records = nlohmann::json::parse (body);
        if (! records.is_array())
            throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
        for (const auto& record : records)
        {
            if (! record.is_object())
                throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
            const auto& id = required (record, "id");
            const auto& trackName = required (record, "trackName");
            const auto& artistName = required (record, "artistName");
            const auto& length = required (record, "duration");
            if (! id.is_number_integer() || ! trackName.is_string() || ! artistName.is_string() || ! length.is_number())
                throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
            const auto instrumental = record.find ("instrumental");
            const bool isInstrumental = instrumental != record.end() && instrumental->is_boolean() && instrumental->get<bool>();
            const auto synced = optionalText (record, "syncedLyrics");
            const auto plain = optionalText (record, "plainLyrics");
            if (isInstrumental)
                continue;
            const bool timed = ! synced.empty() && Lyrics (synced).isSynced();
            auto text = timed ? synced : plain;
            if (text.empty())
                continue;
            result.push_back ({ id.get<std::int64_t>(), trackName.get<std::string>(), artistName.get<std::string>(),
                                length.get<double>(), std::move (text), timed });
        }
    }
    catch (const nlohmann::json::exception&)
    {
        throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
    }
    std::stable_sort (result.begin(), result.end(),
                      [duration] (const Match& a, const Match& b)
                      {
                          const auto da = std::abs (a.duration - duration), db = std::abs (b.duration - duration);
                          if ((da <= 2) != (db <= 2))
                              return da <= 2;
                          if (a.isSynced != b.isSynced)
                              return a.isSynced;
                          return da < db;
                      });
    return result;
}

std::vector<LyricsSearch::Match> LyricsSearch::search (std::string_view title, std::string_view artist, double duration)
{
    {
        const std::scoped_lock lock (mutex);
        if (busy || clock() < nextRequest)
            throw LyricsSearchError (LyricsSearchError::Kind::throttled);
        busy = true;
    }
    struct Release
    {
        LyricsSearch& owner;
        ~Release()
        {
            const std::scoped_lock lock (owner.mutex);
            owner.busy = false;
        }
    } release { *this };

    LyricsResponse response;
    try
    {
        response = transport (request (title, artist, appVersion));
    }
    catch (const std::exception&)
    {
        throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
    }
    {
        const std::scoped_lock lock (mutex);
        nextRequest = clock() + std::chrono::milliseconds (300);
        if (response.statusCode == 429)
        {
            const auto seconds = parseDouble (header (response, "Retry-After").value_or ("")).value_or (60);
            const auto delay = std::max (1.0, seconds) * jitter();
            nextRequest = clock() + std::chrono::duration_cast<std::chrono::steady_clock::duration> (
                                        std::chrono::duration<double> (std::min (delay, 86'400.0)));
            throw LyricsSearchError (LyricsSearchError::Kind::throttled);
        }
    }
    if (response.statusCode != 200)
        throw LyricsSearchError (LyricsSearchError::Kind::unavailable);
    return matches (response.body, duration);
}
} // namespace gc
