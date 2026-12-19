#pragma once

#include "gc/domain/SongInfo.h"
#include "gc/process/CancelToken.h"

#include <juce_core/juce_core.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace gc
{
/** Swift `URLDownloadError`; `what()` is the Swift `errorDescription` text. */
class URLDownloadError : public std::runtime_error
{
public:
    enum class Kind
    {
        invalidAddress,
        toolMissing,
        /** The caller did not confirm the user's right to download the media. */
        notConfirmed,
        failed,
        unexpectedOutput,
        cancelled
    };

    static URLDownloadError invalidAddress();
    static URLDownloadError toolMissing();
    static URLDownloadError notConfirmed();
    static URLDownloadError failed (const std::string& message);
    static URLDownloadError unexpectedOutput();
    static URLDownloadError cancelled();

    Kind kind() const { return errorKind; }
    /** The tool's own message for `failed`. */
    const std::string& message() const { return detail; }

private:
    URLDownloadError (Kind kind, const std::string& description, std::string detail = {});
    Kind errorKind;
    std::string detail;
};

/** A validated absolute http(s) address. */
struct WebAddress
{
    /** The address as given, without surrounding white space. */
    std::string text;
    /** Lower-cased: "http" or "https". */
    std::string scheme;
    std::string host;

    friend bool operator== (const WebAddress&, const WebAddress&) = default;
};

/** The user's explicit confirmation, asked by the UI before every web import,
    that they are entitled to download the media. */
enum class DownloadPermission
{
    notConfirmed,
    confirmedByUser
};

/** Optional import from a web address through a separately installed yt-dlp
    (port of Swift `URLDownloader`, ARCHITECTURE decision 27).

    Only for media the user is entitled to download. The tool runs with an
    argument array (never a shell), ignores user configuration, receives no
    cookies or credentials, and so cannot reach anything behind a login,
    paywall or DRM. Its reported file must lie inside the work folder. */
class URLDownloader
{
public:
    /** `tool` is the argv prefix that runs yt-dlp: normally just the
        executable found by `process::ToolLocator::ytDlp()` (an interpreter
        plus a script for a stand-in). `workDirectory` is a fresh temporary
        folder the caller removes afterwards. */
    URLDownloader (std::vector<std::string> tool, juce::File workDirectory);

    /** Accepts only absolute http(s) addresses with a host.
        @throws URLDownloadError (invalidAddress) */
    static WebAddress validate (std::string_view text);

    static std::vector<std::string> arguments (const WebAddress& address, const std::string& outputTemplate);

    struct Download
    {
        juce::File file;
        std::optional<WebMetadata> metadata;
        /** The page's thumbnail (JPEG), when the site has one. */
        std::optional<juce::File> thumbnail;
    };

    /** Downloads into the work folder and returns the file and what the page
        says about it. Blocks; `cancel` terminates the tool.
        @throws URLDownloadError */
    Download download (const WebAddress& address, DownloadPermission permission,
                       const process::CancelToken* cancel = nullptr) const;

private:
    std::vector<std::string> tool;
    juce::File workDirectory;
};
} // namespace gc
