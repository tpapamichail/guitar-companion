#include "gc/worker/WorkerProtocol.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>
#include <stdexcept>

namespace gc::worker
{
namespace
{
using json = nlohmann::json;

std::string pathOf (const juce::File& file) { return file.getFullPathName().toStdString(); }

/** Thrown inside the decoder when a value does not have the expected shape. */
struct Malformed
{
};

const json& member (const json& object, const char* key)
{
    const auto found = object.find (key);
    if (found == object.end())
        throw Malformed {};
    return *found;
}

std::string requiredString (const json& object, const char* key)
{
    const auto& value = member (object, key);
    if (! value.is_string())
        throw Malformed {};
    return value.get<std::string>();
}

std::optional<std::string> optionalString (const json& object, const char* key)
{
    const auto found = object.find (key);
    if (found == object.end() || ! found->is_string())
        return std::nullopt;
    return found->get<std::string>();
}

bool requiredBool (const json& object, const char* key)
{
    const auto& value = member (object, key);
    if (! value.is_boolean())
        throw Malformed {};
    return value.get<bool>();
}

/** Like `decodeIfPresent(Bool.self)`: absent or null gives the default, any other type fails. */
bool optionalBool (const json& object, const char* key, bool fallback)
{
    const auto found = object.find (key);
    if (found == object.end() || found->is_null())
        return fallback;
    if (! found->is_boolean())
        throw Malformed {};
    return found->get<bool>();
}

double requiredNumber (const json& object, const char* key)
{
    const auto& value = member (object, key);
    if (! value.is_number())
        throw Malformed {};
    return value.get<double>();
}

/** `Int` from JSON: integers, or floats with an integral value (as Foundation decodes them). */
int requiredInt (const json& object, const char* key)
{
    const auto& value = member (object, key);
    if (value.is_number_integer())
    {
        const auto number = value.get<long long>();
        if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
            throw Malformed {};
        return static_cast<int> (number);
    }
    if (value.is_number_float())
    {
        const auto number = value.get<double>();
        if (std::trunc (number) != number || std::abs (number) > std::numeric_limits<int>::max())
            throw Malformed {};
        return static_cast<int> (number);
    }
    throw Malformed {};
}

template <typename Enum, typename Parse>
std::vector<Enum> requiredEnumList (const json& object, const char* key, Parse parse)
{
    const auto& value = member (object, key);
    if (! value.is_array())
        throw Malformed {};
    std::vector<Enum> result;
    for (const auto& item : value)
    {
        if (! item.is_string())
            throw Malformed {};
        const auto parsed = parse (item.get<std::string>());
        if (! parsed)
            throw Malformed {};
        result.push_back (*parsed);
    }
    return result;
}

SeparationModel decodeModel (const json& object)
{
    if (! object.is_object())
        throw Malformed {};
    SeparationModel model;
    model.id = requiredString (object, "id");
    model.displayName = requiredString (object, "display_name");
    model.architecture = requiredString (object, "architecture");
    const auto mode = parseSeparationMode (requiredString (object, "mode"));
    if (! mode)
        throw Malformed {};
    model.mode = *mode;
    model.stems = requiredEnumList<StemKind> (object, "stems", [] (const std::string& text) { return parseStemKind (text); });
    model.qualityTiers = requiredEnumList<QualityTier> (object, "quality_tiers", [] (const std::string& text) { return parseQualityTier (text); });
    model.approxDownloadMB = requiredInt (object, "approx_download_mb");
    model.licenseNote = requiredString (object, "license_note");
    model.isInstalled = requiredBool (object, "installed");
    model.requiresConversion = optionalBool (object, "requires_conversion", false);
    model.isAvailable = optionalBool (object, "available", true);
    return model;
}

WorkerInfo decodeInfo (const json& object)
{
    WorkerInfo info;
    if (const auto found = object.find ("protocol"); found != object.end() && found->is_number_integer())
        info.protocolVersion = static_cast<int> (found->get<long long>());
    info.device = optionalString (object, "device").value_or (optionalString (object, "mlx_device").value_or ("unknown"));
    info.separatorVersion = optionalString (object, "separator_version");
    if (const auto found = object.find ("transcription"); found != object.end() && found->is_boolean())
        info.supportsTranscription = found->get<bool>();
    info.backend = optionalString (object, "backend");
    if (const auto found = object.find ("devices"); found != object.end() && found->is_array())
        for (const auto& device : *found)
            if (device.is_string())
                info.devices.push_back (device.get<std::string>());
    info.startupError = optionalString (object, "startup_error");
    return info;
}

std::vector<TranscribedWord> decodeWords (const json& object)
{
    const auto& words = member (object, "words");
    if (! words.is_array())
        throw Malformed {};
    std::vector<TranscribedWord> result;
    for (const auto& word : words)
    {
        if (! word.is_object())
            throw Malformed {};
        result.push_back ({ requiredString (word, "word"), requiredNumber (word, "start"), requiredNumber (word, "end") });
    }
    return result;
}

std::map<StemKind, juce::File> decodeStems (const json& object)
{
    const auto& stems = member (object, "stems");
    if (! stems.is_object())
        throw Malformed {};
    std::map<StemKind, juce::File> result;
    for (const auto& [name, value] : stems.items())
    {
        const auto kind = parseStemKind (name);
        if (! kind || ! value.is_string())
            throw Malformed {};
        const juce::String path = juce::String::fromUTF8 (value.get<std::string>().c_str());
        if (! juce::File::isAbsolutePath (path))
            throw Malformed {};
        result[*kind] = juce::File (path);
    }
    return result;
}

WorkerEvent decodeObject (const json& object, const std::string& raw)
{
    const auto type = optionalString (object, "type");
    if (! type)
        return UnknownEvent { raw };
    const auto id = optionalString (object, "id");

    if (*type == "error")
        return ErrorEvent { id, optionalString (object, "code").value_or ("unknown"), optionalString (object, "message").value_or ("") };
    if (! id)
        return UnknownEvent { raw };

    if (*type == "hello")
        return HelloEvent { *id, decodeInfo (object) };
    if (*type == "models")
    {
        const auto& list = member (object, "models");
        if (! list.is_array())
            throw Malformed {};
        std::vector<SeparationModel> models;
        for (const auto& item : list)
            models.push_back (decodeModel (item));
        return ModelsEvent { *id, std::move (models) };
    }
    if (*type == "transcription")
    {
        try
        {
            return TranscriptionEvent { *id, decodeWords (object) };
        }
        catch (const Malformed&)
        {
            return ErrorEvent { id, "transcription_failed", "Invalid transcription" };
        }
    }
    if (*type == "accepted")
        return AcceptedEvent { *id };
    if (*type == "status")
    {
        const auto stage = parseSeparationStage (optionalString (object, "stage").value_or (""));
        if (! stage)
            throw Malformed {};
        return StatusEvent { *id, *stage };
    }
    if (*type == "progress")
    {
        const auto fraction = requiredNumber (object, "fraction");
        const auto stage = parseSeparationStage (optionalString (object, "stage").value_or ("")).value_or (SeparationStage::separating);
        return ProgressEvent { *id, stage, fraction };
    }
    if (*type == "result")
    {
        auto stems = decodeStems (object);
        double elapsed = 0;
        if (const auto found = object.find ("elapsed_s"); found != object.end() && found->is_number())
            elapsed = found->get<double>();
        return ResultEvent { *id, std::move (stems), elapsed };
    }
    if (*type == "cancelled")
        return CancelledEvent { *id };
    return UnknownEvent { raw };
}
} // namespace

WorkerRequest WorkerRequest::hello (std::string id) { return { "hello", std::move (id), {} }; }
WorkerRequest WorkerRequest::listModels (std::string id) { return { "list_models", std::move (id), {} }; }
WorkerRequest WorkerRequest::cancel (std::string id) { return { "cancel", std::move (id), {} }; }
WorkerRequest WorkerRequest::shutdown (std::string id) { return { "shutdown", std::move (id), {} }; }

WorkerRequest WorkerRequest::separate (std::string id, const juce::File& input, const juce::File& outputDir, std::string modelID)
{
    return { "separate", std::move (id), { { "input", pathOf (input) }, { "output_dir", pathOf (outputDir) }, { "model", std::move (modelID) } } };
}

WorkerRequest WorkerRequest::transcribe (std::string id, const juce::File& input, std::string language)
{
    return { "transcribe", std::move (id), { { "input", pathOf (input) }, { "language", std::move (language) } } };
}

std::string WorkerRequest::encodedLine() const
{
    // nlohmann's default object is a std::map, so keys come out sorted; `dump`
    // never escapes '/' and keeps non-ASCII text as UTF-8, like the Swift encoder.
    json object = json::object();
    for (const auto& [key, value] : fields)
        object[key] = value;
    object["type"] = type;
    object["id"] = id;
    try
    {
        return object.dump() + "\n";
    }
    catch (const json::exception& error)
    {
        throw std::runtime_error (std::string ("Cannot encode worker request: ") + error.what());
    }
}

std::string_view toString (SeparationStage stage)
{
    switch (stage)
    {
        case SeparationStage::downloadingModel: return "downloading_model";
        case SeparationStage::loadingModel: return "loading_model";
        case SeparationStage::separating: return "separating";
        case SeparationStage::finalizing: return "finalizing";
    }
    return "separating";
}

std::optional<SeparationStage> parseSeparationStage (std::string_view text)
{
    for (auto stage : { SeparationStage::downloadingModel, SeparationStage::loadingModel, SeparationStage::separating, SeparationStage::finalizing })
        if (toString (stage) == text)
            return stage;
    return std::nullopt;
}

const std::vector<std::string>& transcriptionLanguages()
{
    static const std::vector<std::string> languages { "auto", "el", "en", "ar", "de", "es", "fr", "it",
                                                      "ja", "ko", "nl", "pl", "pt", "vi", "zh" };
    return languages;
}

std::optional<std::string> requestID (const WorkerEvent& event)
{
    return std::visit ([] (const auto& value) -> std::optional<std::string>
                       {
                           using T = std::decay_t<decltype (value)>;
                           if constexpr (std::is_same_v<T, UnknownEvent>)
                               return std::nullopt;
                           else
                               return value.id;
                       },
                       event);
}

WorkerEvent decodeEvent (std::string_view line)
{
    std::string raw (line);
    try
    {
        const auto object = json::parse (raw);
        if (! object.is_object())
            return UnknownEvent { raw };
        return decodeObject (object, raw);
    }
    catch (const Malformed&)
    {
        return UnknownEvent { raw };
    }
    catch (const json::exception&)
    {
        return UnknownEvent { raw };
    }
}
} // namespace gc::worker
