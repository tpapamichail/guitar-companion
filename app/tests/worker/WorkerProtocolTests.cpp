// Port of WorkerProtocolTests.swift (+ LineBufferTests) and the additive v1
// hello fields (backend, device, devices, startup_error).
#include <catch2/catch_test_macros.hpp>

#include "gc/persist/SongCodec.h"
#include "gc/worker/LineBuffer.h"
#include "gc/worker/WorkerProtocol.h"

#include <nlohmann/json.hpp>

using namespace gc::worker;
using gc::QualityTier;
using gc::SeparationMode;
using gc::StemKind;

namespace
{
WorkerEvent decode (const std::string& json) { return decodeEvent (json); }

/** An absolute path that is valid on every OS (Windows has no root "/"). */
juce::File absolute (const char* relative)
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-protocol").getChildFile (relative);
}

std::string path (const juce::File& file) { return file.getFullPathName().toStdString(); }
} // namespace

TEST_CASE ("WorkerProtocol: encodes a separate request as a single JSON line", "[worker][protocol]")
{
    const auto input = absolute ("a b/song.mp3");
    const auto out = absolute ("out");
    const auto line = WorkerRequest::separate ("j1", input, out, "m").encodedLine();
    REQUIRE_FALSE (line.empty());
    CHECK (line.back() == '\n');
    CHECK (std::count (line.begin(), line.end(), '\n') == 1);
    const auto object = nlohmann::json::parse (line).get<std::map<std::string, std::string>>();
    CHECK (object == std::map<std::string, std::string> { { "type", "separate" }, { "id", "j1" }, { "input", path (input) }, { "output_dir", path (out) }, { "model", "m" } });
}

TEST_CASE ("WorkerProtocol: keys are sorted and slashes are not escaped, like the Swift encoder", "[worker][protocol]")
{
    WorkerRequest request { "separate", "j1", { { "input", "/a b/Κύμα \"q\".wav" }, { "output_dir", "/out" }, { "model", "m" } } };
    CHECK (request.encodedLine() == "{\"id\":\"j1\",\"input\":\"/a b/Κύμα \\\"q\\\".wav\",\"model\":\"m\",\"output_dir\":\"/out\",\"type\":\"separate\"}\n");
}

TEST_CASE ("WorkerProtocol: encodes cancel, hello, list_models, shutdown and transcribe", "[worker][protocol]")
{
    using Object = std::map<std::string, std::string>;
    auto parse = [] (const WorkerRequest& request) { return nlohmann::json::parse (request.encodedLine()).get<Object>(); };
    CHECK (parse (WorkerRequest::cancel ("j")) == Object { { "type", "cancel" }, { "id", "j" } });
    CHECK (parse (WorkerRequest::hello ("h")) == Object { { "type", "hello" }, { "id", "h" } });
    CHECK (parse (WorkerRequest::listModels ("l")) == Object { { "type", "list_models" }, { "id", "l" } });
    CHECK (parse (WorkerRequest::shutdown ("s")) == Object { { "type", "shutdown" }, { "id", "s" } });
    const auto vocals = absolute ("vocals ; $.wav");
    CHECK (parse (WorkerRequest::transcribe ("t", vocals, "el")) == Object { { "type", "transcribe" }, { "id", "t" }, { "input", path (vocals) }, { "language", "el" } });
}

TEST_CASE ("WorkerProtocol: invalid UTF-8 cannot be encoded", "[worker][protocol]")
{
    WorkerRequest request { "separate", "j", { { "input", std::string ("\xff\xfe") } } };
    CHECK_THROWS_AS (request.encodedLine(), std::runtime_error);
}

TEST_CASE ("WorkerProtocol: decodes hello", "[worker][protocol]")
{
    WorkerInfo expected;
    expected.protocolVersion = 1;
    expected.device = "gpu:0";
    expected.separatorVersion = "0.1.20";
    CHECK (decode (R"({"type":"hello","id":"h","protocol":1,"worker_version":"0.1.0","mlx_device":"gpu:0","separator_version":"0.1.20"})")
           == WorkerEvent { HelloEvent { "h", expected } });
}

TEST_CASE ("WorkerProtocol: decodes the backend fields of hello", "[worker][protocol]")
{
    const auto event = decode (R"({"type":"hello","id":"h","protocol":1,"worker_version":"0.1.0","backend":"torch","device":"cpu","devices":["cuda:0","cpu"],"mlx_device":"unavailable","transcription":true})");
    const auto* hello = std::get_if<HelloEvent> (&event);
    REQUIRE (hello != nullptr);
    CHECK (hello->info.backend == "torch");
    CHECK (hello->info.device == "cpu"); // `device` wins over the v1 `mlx_device`
    CHECK (hello->info.devices == std::vector<std::string> { "cuda:0", "cpu" });
    CHECK (hello->info.supportsTranscription);
    CHECK_FALSE (hello->info.startupError.has_value());
    CHECK_FALSE (hello->info.separatorVersion.has_value());

    const auto broken = decode (R"({"type":"hello","id":"h","protocol":1,"backend":"torch","device":"unavailable","devices":[],"mlx_device":"unavailable","transcription":false,"startup_error":"No module named 'torch'"})");
    const auto* unavailable = std::get_if<HelloEvent> (&broken);
    REQUIRE (unavailable != nullptr);
    CHECK (unavailable->info.device == "unavailable");
    CHECK (unavailable->info.startupError == "No module named 'torch'");
    CHECK (unavailable->info.devices.empty());

    const auto bare = decode (R"({"type":"hello","id":"h"})");
    const auto* minimal = std::get_if<HelloEvent> (&bare);
    REQUIRE (minimal != nullptr);
    CHECK (minimal->info == WorkerInfo {});
}

TEST_CASE ("WorkerProtocol: decodes progress and status", "[worker][protocol]")
{
    CHECK (decode (R"({"type":"progress","id":"j","stage":"separating","fraction":0.25})") == WorkerEvent { ProgressEvent { "j", SeparationStage::separating, 0.25 } });
    CHECK (decode (R"({"type":"progress","id":"j","stage":"downloading_model","fraction":0.5})") == WorkerEvent { ProgressEvent { "j", SeparationStage::downloadingModel, 0.5 } });
    CHECK (decode (R"({"type":"status","id":"j","stage":"downloading_model"})") == WorkerEvent { StatusEvent { "j", SeparationStage::downloadingModel } });
    // Integral fractions are numbers too; an unknown or missing stage means separating.
    CHECK (decode (R"({"type":"progress","id":"j","fraction":1})") == WorkerEvent { ProgressEvent { "j", SeparationStage::separating, 1.0 } });
    CHECK (decode (R"({"type":"progress","id":"j","stage":"x","fraction":0.1})") == WorkerEvent { ProgressEvent { "j", SeparationStage::separating, 0.1 } });
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"progress","id":"j","stage":"separating"})")));
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"status","id":"j","stage":"dreaming"})")));
}

TEST_CASE ("WorkerProtocol: decodes a result into stem files", "[worker][protocol]")
{
    const auto vocals = absolute ("o/vocals.wav");
    const auto instrumental = absolute ("o/instrumental.wav");
    const nlohmann::json line { { "type", "result" }, { "id", "j" }, { "stems", { { "vocals", path (vocals) }, { "instrumental", path (instrumental) } } }, { "elapsed_s", 3.5 } };
    CHECK (decode (line.dump()) == WorkerEvent { ResultEvent { "j", { { StemKind::vocals, vocals }, { StemKind::instrumental, instrumental } }, 3.5 } });

    const nlohmann::json strange { { "type", "result" }, { "id", "j" }, { "stems", { { "kazoo", path (vocals) } } } };
    CHECK (std::holds_alternative<UnknownEvent> (decode (strange.dump())));
    const nlohmann::json relative { { "type", "result" }, { "id", "j" }, { "stems", { { "vocals", "vocals.wav" } } } };
    CHECK (std::holds_alternative<UnknownEvent> (decode (relative.dump())));
}

TEST_CASE ("WorkerProtocol: decodes errors and cancellation", "[worker][protocol]")
{
    CHECK (decode (R"({"type":"error","id":"j","code":"busy","message":"m"})") == WorkerEvent { ErrorEvent { "j", "busy", "m" } });
    CHECK (decode (R"({"type":"error","id":null,"code":"protocol_error","message":"x"})") == WorkerEvent { ErrorEvent { std::nullopt, "protocol_error", "x" } });
    CHECK (decode (R"({"type":"error"})") == WorkerEvent { ErrorEvent { std::nullopt, "unknown", "" } });
    CHECK (decode (R"({"type":"cancelled","id":"j"})") == WorkerEvent { CancelledEvent { "j" } });
    CHECK (decode (R"({"type":"accepted","id":"j"})") == WorkerEvent { AcceptedEvent { "j" } });
}

TEST_CASE ("WorkerProtocol: decodes the model list", "[worker][protocol]")
{
    const auto event = decode (R"({"type":"models","id":"l","models":[{"id":"zf","display_name":"ZF","architecture":"MelBand-RoFormer","mode":"vocals","stems":["vocals","instrumental"],"quality_tiers":["fast"],"approx_download_mb":68,"license_note":"n","installed":true}]})");
    const auto* models = std::get_if<ModelsEvent> (&event);
    REQUIRE (models != nullptr);
    CHECK (models->id == "l");
    const SeparationModel expected { "zf", "ZF", "MelBand-RoFormer", SeparationMode::vocals, { StemKind::vocals, StemKind::instrumental }, { QualityTier::fast }, 68, "n", true };
    CHECK (models->models == std::vector<SeparationModel> { expected });
    CHECK_FALSE (models->models[0].requiresConversion);
    CHECK (models->models[0].isAvailable);
}

TEST_CASE ("WorkerProtocol: decodes conversion and availability", "[worker][protocol]")
{
    const auto event = decode (R"({"type":"models","id":"l","models":[{"id":"sw","display_name":"SW","architecture":"BS-RoFormer","mode":"band6","stems":["vocals","drums","bass","guitar","piano","other"],"quality_tiers":["balanced"],"approx_download_mb":700,"license_note":"","installed":false,"requires_conversion":true,"available":false}]})");
    const auto* models = std::get_if<ModelsEvent> (&event);
    REQUIRE (models != nullptr);
    REQUIRE (models->models.size() == 1);
    CHECK (models->models[0].requiresConversion);
    CHECK_FALSE (models->models[0].isAvailable);
    CHECK (models->models[0].stems.size() == 6);
}

TEST_CASE ("WorkerProtocol: a malformed model list is unknown", "[worker][protocol]")
{
    // Missing required key, unknown stem, wrong type: the Swift decoder rejects the whole list.
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"models","id":"l","models":[{"id":"zf"}]})")));
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"models","id":"l","models":[{"id":"zf","display_name":"ZF","architecture":"x","mode":"vocals","stems":["kazoo"],"quality_tiers":["fast"],"approx_download_mb":1,"license_note":"","installed":true}]})")));
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"models","id":"l","models":[{"id":"zf","display_name":"ZF","architecture":"x","mode":"vocals","stems":["vocals"],"quality_tiers":["fast"],"approx_download_mb":"1","license_note":"","installed":true}]})")));
    CHECK (std::holds_alternative<UnknownEvent> (decode (R"({"type":"models","id":"l"})")));
}

TEST_CASE ("WorkerProtocol: decodes studio quality and persists the separation", "[worker][protocol]")
{
    const auto event = decode (R"({"type":"models","id":"l","models":[{"id":"studio-band6","display_name":"Studio","architecture":"Ensemble","mode":"band6","stems":["vocals","drums","bass","guitar","piano","other"],"quality_tiers":["studio"],"approx_download_mb":1996,"license_note":"","installed":false,"requires_conversion":true,"available":true}]})");
    const auto* models = std::get_if<ModelsEvent> (&event);
    REQUIRE (models != nullptr);
    REQUIRE (models->models.size() == 1);
    REQUIRE (models->models[0].qualityTiers.size() == 1);
    const gc::SeparationRecord record { "studio-band6", "Studio", models->models[0].qualityTiers[0], gc::Date::now(), 30 };
    const auto restored = gc::persist::decodeSeparationRecord (nlohmann::json::parse (gc::persist::encodeSeparationRecord (record).dump()));
    CHECK (gc::toString (restored.quality) == "studio");
}

TEST_CASE ("WorkerProtocol: decodes transcribed words", "[worker][protocol]")
{
    CHECK (decode (R"({"type":"transcription","id":"t","words":[{"word":"Κύμα","start":2.5,"end":3}]})") == WorkerEvent { TranscriptionEvent { "t", { { "Κύμα", 2.5, 3.0 } } } });
    CHECK (decode (R"({"type":"transcription","id":"t","words":[{"word":"x"}]})") == WorkerEvent { ErrorEvent { "t", "transcription_failed", "Invalid transcription" } });
}

TEST_CASE ("WorkerProtocol: request ids", "[worker][protocol]")
{
    CHECK (requestID (decode (R"({"type":"accepted","id":"a"})")) == "a");
    CHECK (requestID (decode (R"({"type":"error","id":null,"code":"c","message":""})")) == std::nullopt);
    CHECK (requestID (decode ("not json")) == std::nullopt);
}

TEST_CASE ("WorkerProtocol: a malformed line becomes unknown", "[worker][protocol]")
{
    CHECK (decode ("not json") == WorkerEvent { UnknownEvent { "not json" } });
    CHECK (decode (R"({"type":"surprise","id":"x"})") == WorkerEvent { UnknownEvent { R"({"type":"surprise","id":"x"})" } });
    CHECK (decode (R"(["hello"])") == WorkerEvent { UnknownEvent { R"(["hello"])" } });
    CHECK (decode (R"({"type":"cancelled"})") == WorkerEvent { UnknownEvent { R"({"type":"cancelled"})" } });
}

TEST_CASE ("WorkerProtocol: transcription languages match the Swift list", "[worker][protocol]")
{
    CHECK (transcriptionLanguages() == std::vector<std::string> { "auto", "el", "en", "ar", "de", "es", "fr", "it", "ja", "ko", "nl", "pl", "pt", "vi", "zh" });
}

TEST_CASE ("LineBuffer: splits complete lines and keeps the remainder", "[worker][protocol]")
{
    LineBuffer buffer;
    CHECK (buffer.append ("ab\ncd") == std::vector<std::string> { "ab" });
    CHECK (buffer.append ("e\n\nf\n") == std::vector<std::string> { "cde", "f" });
}

TEST_CASE ("LineBuffer: drops the carriage return of Windows line endings", "[worker][protocol]")
{
    LineBuffer buffer;
    CHECK (buffer.append ("ab\r\n\r\ncd\r") == std::vector<std::string> { "ab" });
    CHECK (buffer.append ("\n") == std::vector<std::string> { "cd" });
}
