#pragma once

#include "gc/domain/StemKind.h"

#include <juce_core/juce_core.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/* C++ side of the JSON Lines protocol (docs/WORKER_PROTOCOL.md, v1 with the
   additive backend/device fields). Port of Worker/WorkerProtocol.swift. */
namespace gc::worker
{
/** One request line. Every value is a string; `encodedLine` writes the keys
    sorted and slashes unescaped, like the Swift encoder. */
struct WorkerRequest
{
    std::string type;
    std::string id;
    /** Extra string fields (`input`, `output_dir`, `model`, `language`). */
    std::map<std::string, std::string> fields;

    static WorkerRequest hello (std::string id);
    static WorkerRequest listModels (std::string id);
    static WorkerRequest separate (std::string id, const juce::File& input, const juce::File& outputDir, std::string modelID);
    static WorkerRequest transcribe (std::string id, const juce::File& input, std::string language);
    static WorkerRequest cancel (std::string id);
    static WorkerRequest shutdown (std::string id);

    /** One JSON object terminated by `\n`.
        @throws std::runtime_error when a value is not valid UTF-8. */
    std::string encodedLine() const;

    bool operator== (const WorkerRequest&) const = default;
};

/** The worker's `hello`. */
struct WorkerInfo
{
    int protocolVersion = 0;
    /** The device in use: `device`, else the v1 `mlx_device`, else "unknown". */
    std::string device = "unknown";
    std::optional<std::string> separatorVersion;
    bool supportsTranscription = false;
    /** Additive v1 fields (absent from older workers). */
    std::optional<std::string> backend;
    std::vector<std::string> devices;
    std::optional<std::string> startupError;

    bool operator== (const WorkerInfo&) const = default;
};

struct SeparationModel
{
    std::string id;
    std::string displayName;
    std::string architecture;
    SeparationMode mode = SeparationMode::vocals;
    std::vector<StemKind> stems;
    std::vector<QualityTier> qualityTiers;
    int approxDownloadMB = 0;
    std::string licenseNote;
    bool isInstalled = false;
    /** First use converts a PyTorch checkpoint (one-time download + conversion). */
    bool requiresConversion = false;
    /** False when the model cannot run in this worker setup (e.g. converter missing). */
    bool isAvailable = true;

    bool operator== (const SeparationModel&) const = default;
};

enum class SeparationStage
{
    downloadingModel,
    loadingModel,
    separating,
    finalizing
};

std::string_view toString (SeparationStage stage);
std::optional<SeparationStage> parseSeparationStage (std::string_view text);

/** A word with its time in the source, as the worker transcribes it. */
struct TranscribedWord
{
    std::string word;
    double start = 0;
    double end = 0;

    bool operator== (const TranscribedWord&) const = default;
};

/** Languages the worker can transcribe (`auto` = detect). */
const std::vector<std::string>& transcriptionLanguages();

struct HelloEvent
{
    std::string id;
    WorkerInfo info;
    bool operator== (const HelloEvent&) const = default;
};

struct ModelsEvent
{
    std::string id;
    std::vector<SeparationModel> models;
    bool operator== (const ModelsEvent&) const = default;
};

struct TranscriptionEvent
{
    std::string id;
    std::vector<TranscribedWord> words;
    bool operator== (const TranscriptionEvent&) const = default;
};

struct AcceptedEvent
{
    std::string id;
    bool operator== (const AcceptedEvent&) const = default;
};

struct StatusEvent
{
    std::string id;
    SeparationStage stage = SeparationStage::separating;
    bool operator== (const StatusEvent&) const = default;
};

struct ProgressEvent
{
    std::string id;
    SeparationStage stage = SeparationStage::separating;
    double fraction = 0;
    bool operator== (const ProgressEvent&) const = default;
};

struct ResultEvent
{
    std::string id;
    std::map<StemKind, juce::File> stems;
    double elapsed = 0;
    bool operator== (const ResultEvent&) const = default;
};

struct ErrorEvent
{
    std::optional<std::string> id;
    std::string code;
    std::string message;
    bool operator== (const ErrorEvent&) const = default;
};

struct CancelledEvent
{
    std::string id;
    bool operator== (const CancelledEvent&) const = default;
};

/** A line that is not a known, well-formed event (kept verbatim). */
struct UnknownEvent
{
    std::string raw;
    bool operator== (const UnknownEvent&) const = default;
};

using WorkerEvent = std::variant<HelloEvent, ModelsEvent, TranscriptionEvent, AcceptedEvent, StatusEvent,
                                 ProgressEvent, ResultEvent, ErrorEvent, CancelledEvent, UnknownEvent>;

/** The id of the request the event answers (none for unknown lines and
    id-less errors). */
std::optional<std::string> requestID (const WorkerEvent& event);

/** Never throws: anything unexpected becomes `UnknownEvent`. */
WorkerEvent decodeEvent (std::string_view line);
} // namespace gc::worker
