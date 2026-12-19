#include "gc/import/URLDownloader.h"

#include "gc/process/ChildProcess.h"
#include "gc/process/ToolLocator.h"
#include "gc/support/TextFold.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>

namespace gc
{
URLDownloadError::URLDownloadError (Kind kind, const std::string& description, std::string message)
    : std::runtime_error (description), errorKind (kind), detail (std::move (message))
{
}

URLDownloadError URLDownloadError::invalidAddress()
{
    return { Kind::invalidAddress, "Enter a web address starting with https:// or http://." };
}

URLDownloadError URLDownloadError::toolMissing()
{
    return { Kind::toolMissing, "yt-dlp and FFmpeg are needed. Install them with Homebrew: brew install yt-dlp ffmpeg" };
}

URLDownloadError URLDownloadError::notConfirmed()
{
    return { Kind::notConfirmed, "Confirm that you may download this media before importing it." };
}

URLDownloadError URLDownloadError::failed (const std::string& message)
{
    return { Kind::failed, "The download failed: " + message, message };
}

URLDownloadError URLDownloadError::unexpectedOutput()
{
    return { Kind::unexpectedOutput, "The downloader reported an unexpected file." };
}

URLDownloadError URLDownloadError::cancelled() { return { Kind::cancelled, "The download was cancelled." }; }

namespace
{
namespace fs = std::filesystem;

fs::path toPath (const juce::String& utf8Path)
{
    const auto utf8 = utf8Path.toStdString();
    return fs::path (std::u8string (utf8.begin(), utf8.end()));
}

juce::File toFile (const fs::path& path)
{
    const auto utf8 = path.u8string();
    return juce::File (juce::String::fromUTF8 (reinterpret_cast<const char*> (utf8.c_str()), static_cast<int> (utf8.size())));
}

/** Every symbolic link resolved; empty when the path does not exist. */
fs::path canonicalPath (const fs::path& path)
{
    std::error_code error;
    auto result = fs::canonical (path, error);
    return error ? fs::path() : result;
}

/** `inner` lies strictly below `outer` (both canonical). */
bool isStrictlyWithin (const fs::path& inner, const fs::path& outer)
{
    if (inner.empty() || outer.empty())
        return false;
    const auto relative = inner.lexically_relative (outer);
    return ! relative.empty() && relative != "." && *relative.begin() != "..";
}

bool isUnicodeWhitespace (juce::juce_wchar c)
{
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A)
           || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

/** Characters RFC 3986 never allows unescaped in a URL (Foundation's
    `URLComponents(string:)` rejects them too). */
bool isForbidden (juce::juce_wchar c)
{
    return c < 0x20 || c == 0x7F || c == '"' || c == '<' || c == '>' || c == '\\' || c == '^' || c == '`' || c == '{'
           || c == '|' || c == '}';
}

bool isSchemeCharacter (char c, bool first)
{
    const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    return first ? letter : letter || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
}

std::vector<std::string> nonEmptyLines (const std::string& text)
{
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size())
    {
        auto end = text.find ('\n', start);
        if (end == std::string::npos)
            end = text.size();
        auto line = text.substr (start, end - start);
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        if (! line.empty())
            lines.push_back (std::move (line));
        start = end + 1;
    }
    return lines;
}

/** PATH holds only the fixed tool directories (yt-dlp needs ffmpeg there);
    HOME is the work folder so no user configuration, cache or cookie is read. */
std::map<std::string, std::string> toolEnvironment (const juce::File& work)
{
    std::map<std::string, std::string> environment;
    const auto home = work.getFullPathName().toStdString();
    std::vector<std::string> directories;
    for (const auto& directory : process::ToolLocator::standardDirectories())
        directories.push_back (directory.getFullPathName().toStdString());
#if JUCE_WINDOWS
    const auto root = juce::SystemStats::getEnvironmentVariable ("SystemRoot", "C:\\Windows").toStdString();
    directories.push_back (root + "\\System32");
    directories.push_back (root);
    const char* separator = ";";
    environment["SYSTEMROOT"] = root;
    environment["WINDIR"] = root;
    environment["USERPROFILE"] = home;
    environment["APPDATA"] = home;
    environment["LOCALAPPDATA"] = home;
    environment["TEMP"] = home;
    environment["TMP"] = home;
    // yt-dlp is a Python program: print paths as UTF-8, not the ANSI code page.
    environment["PYTHONUTF8"] = "1";
    environment["PYTHONIOENCODING"] = "utf-8";
#else
    for (const auto* directory : { "/usr/bin", "/bin" })
        directories.emplace_back (directory);
    const char* separator = ":";
#endif
    std::string path;
    std::vector<std::string> seen;
    for (const auto& directory : directories)
    {
        if (std::find (seen.begin(), seen.end(), directory) != seen.end())
            continue;
        seen.push_back (directory);
        path += (path.empty() ? "" : separator) + directory;
    }
    environment["PATH"] = path;
    environment["HOME"] = home;
    environment["LANG"] = "en_US.UTF-8";
    return environment;
}
} // namespace

URLDownloader::URLDownloader (std::vector<std::string> t, juce::File work) : tool (std::move (t)), workDirectory (std::move (work)) {}

WebAddress URLDownloader::validate (std::string_view text)
{
    const auto trimmed = text::trimWhitespace (text);
    if (trimmed.empty() || ! juce::CharPointer_UTF8::isValidString (trimmed.data(), static_cast<int> (trimmed.size())))
        throw URLDownloadError::invalidAddress();
    for (auto p = juce::CharPointer_UTF8 (trimmed.data()); ! p.isEmpty(); ++p)
        if (isUnicodeWhitespace (*p) || isForbidden (*p))
            throw URLDownloadError::invalidAddress();

    const auto colon = trimmed.find (':');
    if (colon == std::string::npos || colon == 0)
        throw URLDownloadError::invalidAddress();
    std::string scheme;
    for (std::size_t i = 0; i < colon; ++i)
    {
        if (! isSchemeCharacter (trimmed[i], i == 0))
            throw URLDownloadError::invalidAddress();
        scheme += static_cast<char> (std::tolower (static_cast<unsigned char> (trimmed[i])));
    }
    if ((scheme != "https" && scheme != "http") || trimmed.compare (colon + 1, 2, "//") != 0)
        throw URLDownloadError::invalidAddress();

    const auto authorityStart = colon + 3;
    const auto authorityEnd = std::min (trimmed.find_first_of ("/?#", authorityStart), trimmed.size());
    auto authority = std::string_view (trimmed).substr (authorityStart, authorityEnd - authorityStart);
    if (const auto at = authority.rfind ('@'); at != std::string_view::npos)
        authority.remove_prefix (at + 1);
    std::string_view host = authority, port;
    if (authority.starts_with ('['))
    {
        const auto close = authority.find (']');
        if (close == std::string_view::npos)
            throw URLDownloadError::invalidAddress();
        host = authority.substr (0, close + 1);
        const auto rest = authority.substr (close + 1);
        if (! rest.empty() && rest.front() != ':')
            throw URLDownloadError::invalidAddress();
        port = rest.empty() ? rest : rest.substr (1);
    }
    else if (const auto portColon = authority.find (':'); portColon != std::string_view::npos)
    {
        host = authority.substr (0, portColon);
        port = authority.substr (portColon + 1);
    }
    if (host.empty() || ! std::all_of (port.begin(), port.end(), [] (char c) { return c >= '0' && c <= '9'; }))
        throw URLDownloadError::invalidAddress();
    return { trimmed, scheme, std::string (host) };
}

std::vector<std::string> URLDownloader::arguments (const WebAddress& address, const std::string& outputTemplate)
{
    return {
        "--ignore-config", "--no-playlist", "--no-cache-dir", "--no-progress", "--no-mtime", "--restrict-filenames", "--no-part",
        "-f", "bestaudio/best",
        // Decode to WAV (needs ffmpeg): the best stream is often Opus/WebM, which
        // the importer does not read; WAV avoids a second lossy encode.
        "--extract-audio", "--audio-format", "wav",
        // Cover art: the page's thumbnail, converted from WebP by ffmpeg.
        "--write-thumbnail", "--convert-thumbnails", "jpg",
        "-o", outputTemplate,
        "--print", "after_move:%(.{title,uploader,artist,track})j",
        "--print", "after_move:filepath",
        "--", address.text,
    };
}

URLDownloader::Download URLDownloader::download (const WebAddress& address, DownloadPermission permission,
                                                 const process::CancelToken* cancel) const
{
    if (permission != DownloadPermission::confirmedByUser)
        throw URLDownloadError::notConfirmed();
    if (tool.empty() || ! juce::File::isAbsolutePath (juce::String (tool.front()))
        || ! process::ToolLocator::isExecutableFile (juce::File (juce::String (tool.front()))))
        throw URLDownloadError::toolMissing();
    if (! workDirectory.createDirectory())
        throw URLDownloadError::failed ("cannot create " + workDirectory.getFullPathName().toStdString());

    process::ProcessSpec spec;
    spec.executable = juce::File (juce::String (tool.front()));
    spec.arguments.assign (tool.begin() + 1, tool.end());
    const auto outputTemplate = workDirectory.getChildFile ("download.%(ext)s").getFullPathName().toStdString();
    for (auto& argument : arguments (address, outputTemplate))
        spec.arguments.push_back (std::move (argument));
    spec.environment = toolEnvironment (workDirectory);
    spec.workingDirectory = workDirectory;
    spec.standardInput = process::ProcessSpec::Input::none;
    spec.standardOutput = process::ProcessSpec::Output::pipe;
    spec.standardError = process::ProcessSpec::Errors::pipe;

    process::ProcessResult result;
    try
    {
        result = process::run (spec, {}, cancel);
    }
    catch (const process::ProcessError& error)
    {
        throw URLDownloadError::failed (error.what());
    }
    if (result.cancelled || (cancel != nullptr && cancel->isCancelled()))
        throw URLDownloadError::cancelled();
    if (result.exitStatus != 0)
    {
        const auto lines = nonEmptyLines (result.errors);
        const auto error = std::find_if (lines.rbegin(), lines.rend(), [] (const std::string& line) { return line.starts_with ("ERROR"); });
        throw URLDownloadError::failed (error != lines.rend() ? *error
                                        : ! lines.empty()     ? lines.back()
                                                              : "exit status " + std::to_string (result.exitStatus));
    }

    const auto lines = nonEmptyLines (result.output);
    if (lines.empty())
        throw URLDownloadError::unexpectedOutput();
    std::optional<WebMetadata> metadata;
    for (auto line = lines.rbegin() + 1; line != lines.rend() && ! metadata; ++line)
        metadata = WebMetadata::fromJsonLine (*line);

    const juce::String reported = juce::String::fromUTF8 (lines.back().c_str());
    if (! juce::File::isAbsolutePath (reported))
        throw URLDownloadError::unexpectedOutput();
    const auto file = canonicalPath (toPath (reported));
    const auto folder = canonicalPath (toPath (workDirectory.getFullPathName()));
    std::error_code error;
    if (! isStrictlyWithin (file, folder) || ! fs::is_regular_file (file, error))
        throw URLDownloadError::unexpectedOutput();

    Download download;
    download.file = toFile (file);
    download.metadata = std::move (metadata);
    // The thumbnail must stay inside the work folder too (the caller reads it).
    if (const auto thumbnail = canonicalPath (fs::path (file).replace_extension (".jpg"));
        isStrictlyWithin (thumbnail, folder) && fs::is_regular_file (thumbnail, error))
        download.thumbnail = toFile (thumbnail);
    return download;
}
} // namespace gc
