#include "gc/persist/SongCodec.h"

namespace gc::persist
{
namespace
{
    using nlohmann::json;

    // MARK: Generic helpers

    template <typename Value, typename Encode>
    json encodeArray (const std::vector<Value>& values, Encode&& encode)
    {
        auto array = json::array();
        for (const auto& value : values)
            array.push_back (encode (value));
        return array;
    }

    template <typename Decode>
    auto decodeArray (const json& value, const std::string& path, Decode&& decode)
    {
        if (! value.is_array())
            throw DecodeError (path + ": expected an array");
        std::vector<decltype (decode (value, path))> result;
        result.reserve (value.size());
        for (std::size_t i = 0; i < value.size(); ++i)
        {
            const auto elementPath = path + "[" + std::to_string (i) + "]";
            if (value[i].is_null())
                throw DecodeError (elementPath + ": unexpected null");
            result.push_back (decode (value[i], elementPath));
        }
        return result;
    }

    /** `{stemKind: value}`; an unknown stem key fails like Swift's CodingKeyRepresentable decoding. */
    template <typename Decode>
    auto decodeStemMap (const json& value, const std::string& path, Decode&& decode)
    {
        if (! value.is_object())
            throw DecodeError (path + ": expected an object");
        std::map<StemKind, decltype (decode (value, path))> result;
        for (const auto& [key, element] : value.items())
        {
            const auto elementPath = path + "." + key;
            const auto kind = parseStemKind (key);
            if (! kind)
                throw DecodeError (elementPath + ": unknown stem kind");
            if (element.is_null())
                throw DecodeError (elementPath + ": unexpected null");
            result.emplace (*kind, decode (element, elementPath));
        }
        return result;
    }

    template <typename Value, typename Encode>
    json encodeStemMap (const std::map<StemKind, Value>& values, Encode&& encode)
    {
        auto object = json::object();
        for (const auto& [kind, value] : values)
            object[std::string (toString (kind))] = encode (value);
        return object;
    }

    template <typename Parse>
    auto readRaw (Parse&& parse, const char* what)
    {
        return [parse, what] (const json& value, const std::string& path)
        {
            const auto raw = readString (value, path);
            const auto parsed = parse (raw);
            if (! parsed)
                throw DecodeError (path + ": invalid " + what + " raw value '" + raw + "'");
            return *parsed;
        };
    }

    std::string readStringAt (const json& value, const std::string& path) { return readString (value, path); }
    double readDoubleAt (const json& value, const std::string& path) { return readDouble (value, path); }
    json encodeString (const std::string& text) { return text; }
    json encodeDouble (double value) { return jsonNumber (value); }
} // namespace

// MARK: Parts

json encodeSeparationRecord (const SeparationRecord& record)
{
    return { { "modelID", record.modelID },
             { "modelName", record.modelName },
             { "quality", std::string (toString (record.quality)) },
             { "date", jsonDate (record.date) },
             { "elapsedSeconds", jsonNumber (record.elapsedSeconds) } };
}

SeparationRecord decodeSeparationRecord (const json& value, const std::string& path)
{
    const Fields f (value, path);
    return { f.required ("modelID", readString),
             f.required ("modelName", readString),
             f.required ("quality", readRaw (parseQualityTier, "quality tier")),
             f.required ("date", readDate),
             f.required ("elapsedSeconds", readDouble) };
}

json encodeChannelState (const ChannelState& channel)
{
    return { { "volume", jsonNumber (channel.volume) },
             { "pan", jsonNumber (channel.pan) },
             { "isMuted", channel.isMuted },
             { "isSoloed", channel.isSoloed } };
}

ChannelState decodeChannelState (const json& value, const std::string& path)
{
    // Synthesized decoder: all four keys are required despite the defaults.
    const Fields f (value, path);
    return { f.required ("volume", readFloat), f.required ("pan", readFloat), f.required ("isMuted", readBool),
             f.required ("isSoloed", readBool) };
}

json encodeMixerState (const MixerState& mixer)
{
    return { { "channels", encodeStemMap (mixer.channels, encodeChannelState) },
             { "masterVolume", jsonNumber (mixer.masterVolume) },
             { "vocalLeveling", mixer.vocalLeveling },
             { "stabilizeBacking", mixer.stabilizeBacking } };
}

MixerState decodeMixerState (const json& value, const std::string& path)
{
    const Fields f (value, path);
    MixerState mixer;
    mixer.channels = decodeStemMap (f.require ("channels"), f.pathOf ("channels"),
                                    [] (const json& v, const std::string& p) { return decodeChannelState (v, p); });
    mixer.masterVolume = f.optional ("masterVolume", readFloat).value_or (1.0f);
    mixer.stabilizeBacking = f.optional ("stabilizeBacking", readBool).value_or (false);
    mixer.vocalLeveling = f.optional ("vocalLeveling", readBool).value_or (false);
    return mixer;
}

json encodeSavedLoop (const SavedLoop& loop)
{
    return { { "id", loop.id.upperString() },
             { "name", loop.name },
             { "region", { { "start", jsonNumber (loop.region.start()) }, { "end", jsonNumber (loop.region.end()) } } } };
}

SavedLoop decodeSavedLoop (const json& value, const std::string& path)
{
    const Fields f (value, path);
    const auto id = f.required ("id", readUuid);
    auto name = f.required ("name", readString);
    const Fields region (f.require ("region"), f.pathOf ("region"));
    // Swift's synthesized LoopRegion decoder does not re-validate.
    return { id, std::move (name), LoopRegion::unchecked (region.required ("start", readDouble), region.required ("end", readDouble)) };
}

json encodePracticeSettings (const PracticeSettings& settings)
{
    return { { "rate", jsonNumber (settings.rate) },
             { "pitchSemitones", jsonNumber (settings.pitchSemitones) },
             { "metronome", settings.metronome },
             { "countInBars", settings.countInBars },
             { "clickVolume", jsonNumber (settings.clickVolume) } };
}

PracticeSettings decodePracticeSettings (const json& value, const std::string& path)
{
    const Fields f (value, path);
    PracticeSettings settings;
    settings.rate = f.optional ("rate", readFloat).value_or (1.0f);
    settings.pitchSemitones = f.optional ("pitchSemitones", readFloat).value_or (0.0f);
    settings.metronome = f.optional ("metronome", readBool).value_or (false);
    settings.countInBars = f.optional ("countInBars", readInt).value_or (0);
    settings.clickVolume = f.optional ("clickVolume", readFloat).value_or (0.8f);
    return settings;
}

json encodeSavedMix (const SavedMix& mix)
{
    json object { { "id", mix.id.upperString() },
                  { "name", mix.name },
                  { "channels", encodeStemMap (mix.channels, encodeChannelState) },
                  { "masterVolume", jsonNumber (mix.masterVolume) } };
    if (mix.stabilizeBacking)
        object["stabilizeBacking"] = *mix.stabilizeBacking;
    if (mix.vocalLeveling)
        object["vocalLeveling"] = *mix.vocalLeveling;
    return object;
}

SavedMix decodeSavedMix (const json& value, const std::string& path)
{
    const Fields f (value, path);
    SavedMix mix;
    mix.id = f.required ("id", readUuid);
    mix.name = f.required ("name", readString);
    mix.channels = decodeStemMap (f.require ("channels"), f.pathOf ("channels"),
                                  [] (const json& v, const std::string& p) { return decodeChannelState (v, p); });
    mix.masterVolume = f.required ("masterVolume", readFloat);
    mix.stabilizeBacking = f.optional ("stabilizeBacking", readBool);
    mix.vocalLeveling = f.optional ("vocalLeveling", readBool);
    return mix;
}

json encodeTake (const Take& take)
{
    return { { "id", take.id.upperString() },
             { "name", take.name },
             { "fileName", take.fileName },
             { "date", jsonDate (take.date) },
             { "start", jsonNumber (take.start) },
             { "end", jsonNumber (take.end) },
             { "rate", jsonNumber (take.rate) },
             { "volume", jsonNumber (take.volume) },
             { "isMuted", take.isMuted } };
}

Take decodeTake (const json& value, const std::string& path)
{
    const Fields f (value, path);
    Take take;
    take.id = f.required ("id", readUuid);
    take.name = f.required ("name", readString);
    take.fileName = f.required ("fileName", readString);
    take.date = f.required ("date", readDate);
    take.start = f.optional ("start", readDouble).value_or (0.0);
    take.end = f.optional ("end", readDouble).value_or (0.0);
    take.rate = f.optional ("rate", readDouble).value_or (1.0);
    take.volume = f.optional ("volume", readFloat).value_or (1.0f);
    take.isMuted = f.optional ("isMuted", readBool).value_or (false);
    return take;
}

json encodeMusicalKey (const MusicalKey& key) { return { { "tonic", key.tonic }, { "isMinor", key.isMinor } }; }

MusicalKey decodeMusicalKey (const json& value, const std::string& path)
{
    // Synthesized decoder: the stored tonic is kept as is (no wrapping).
    const Fields f (value, path);
    MusicalKey key;
    key.tonic = f.required ("tonic", readInt);
    key.isMinor = f.required ("isMinor", readBool);
    return key;
}

json encodeChord (const Chord& chord)
{
    json object { { "root", chord.root() }, { "quality", std::string (Chord::toString (chord.quality())) } };
    if (chord.bass())
        object["bass"] = *chord.bass();
    return object;
}

Chord decodeChord (const json& value, const std::string& path)
{
    const Fields f (value, path);
    const auto root = f.required ("root", readInt);
    if (const auto quality = f.optional ("quality", readRaw (Chord::parseQuality, "chord quality")))
        return Chord (root, *quality, f.optional ("bass", readInt));
    return Chord (root, f.required ("isMinor", readBool)); // legacy triads
}

json encodeChordSegment (const ChordSegment& segment)
{
    json object { { "start", jsonNumber (segment.start) },
                  { "end", jsonNumber (segment.end) },
                  { "confidence", jsonNumber (segment.confidence) } };
    if (segment.chord)
        object["chord"] = encodeChord (*segment.chord);
    return object;
}

ChordSegment decodeChordSegment (const json& value, const std::string& path)
{
    const Fields f (value, path);
    ChordSegment segment;
    segment.start = f.required ("start", readDouble);
    segment.end = f.required ("end", readDouble);
    segment.chord = f.optional ("chord", [] (const json& v, const std::string& p) { return decodeChord (v, p); });
    segment.confidence = f.required ("confidence", readDouble);
    return segment;
}

json encodeMeterEstimate (const MeterEstimate& estimate)
{
    return { { "meter", std::string (toString (estimate.meter)) },
             { "offset", estimate.offset },
             { "division", estimate.division },
             { "confidence", jsonNumber (estimate.confidence) } };
}

MeterEstimate decodeMeterEstimate (const json& value, const std::string& path)
{
    const Fields f (value, path);
    return { f.required ("meter", readRaw (parseMeter, "meter")), f.required ("offset", readInt),
             f.required ("division", readInt), f.required ("confidence", readDouble) };
}

json encodeSongAnalysis (const SongAnalysis& analysis)
{
    json object { { "version", analysis.version },
                  { "stemsFolder", analysis.stemsFolder },
                  { "detectedBPM", jsonNumber (analysis.detectedBPM) },
                  { "bpmConfidence", jsonNumber (analysis.bpmConfidence) },
                  { "detectedFirstBeat", jsonNumber (analysis.detectedFirstBeat) },
                  { "keyConfidence", jsonNumber (analysis.keyConfidence) },
                  { "chords", encodeArray (analysis.chords, encodeChordSegment) },
                  { "barOffset", analysis.barOffset } };
    if (analysis.detectedBeats)
        object["detectedBeats"] = encodeArray (*analysis.detectedBeats, encodeDouble);
    if (analysis.detectedKey)
        object["detectedKey"] = encodeMusicalKey (*analysis.detectedKey);
    if (analysis.detectedMeter)
        object["detectedMeter"] = encodeMeterEstimate (*analysis.detectedMeter);
    if (analysis.meterOverride)
        object["meterOverride"] = std::string (toString (*analysis.meterOverride));
    if (analysis.bpmOverride)
        object["bpmOverride"] = jsonNumber (*analysis.bpmOverride);
    if (analysis.firstBeatOverride)
        object["firstBeatOverride"] = jsonNumber (*analysis.firstBeatOverride);
    if (analysis.keyOverride)
        object["keyOverride"] = encodeMusicalKey (*analysis.keyOverride);
    return object;
}

SongAnalysis decodeSongAnalysis (const json& value, const std::string& path)
{
    const Fields f (value, path);
    const auto key = [] (const json& v, const std::string& p) { return decodeMusicalKey (v, p); };
    SongAnalysis analysis;
    analysis.version = f.required ("version", readInt);
    analysis.stemsFolder = f.required ("stemsFolder", readString);
    analysis.detectedBPM = f.required ("detectedBPM", readDouble);
    analysis.bpmConfidence = f.required ("bpmConfidence", readDouble);
    analysis.detectedFirstBeat = f.required ("detectedFirstBeat", readDouble);
    analysis.detectedBeats = f.optional ("detectedBeats", [] (const json& v, const std::string& p)
                                         { return decodeArray (v, p, readDoubleAt); });
    analysis.detectedKey = f.optional ("detectedKey", key);
    analysis.keyConfidence = f.required ("keyConfidence", readDouble);
    analysis.chords = decodeArray (f.require ("chords"), f.pathOf ("chords"),
                                   [] (const json& v, const std::string& p) { return decodeChordSegment (v, p); });
    analysis.detectedMeter = f.optional ("detectedMeter", [] (const json& v, const std::string& p)
                                         { return decodeMeterEstimate (v, p); });
    analysis.meterOverride = f.optional ("meterOverride", readRaw (parseMeter, "meter"));
    analysis.bpmOverride = f.optional ("bpmOverride", readDouble);
    analysis.firstBeatOverride = f.optional ("firstBeatOverride", readDouble);
    analysis.keyOverride = f.optional ("keyOverride", key);
    analysis.barOffset = f.required ("barOffset", readInt);
    return analysis;
}

// MARK: Song

json encodeSong (const Song& song)
{
    json object { { "id", song.id.upperString() },
                  { "title", song.title },
                  { "artist", song.artist },
                  { "album", song.album },
                  { "durationSeconds", jsonNumber (song.durationSeconds) },
                  { "sampleRate", jsonNumber (song.sampleRate) },
                  { "sourceFileName", song.sourceFileName },
                  { "originalPath", song.originalPath },
                  { "stems", encodeStemMap (song.stems, encodeString) },
                  { "isFavorite", song.isFavorite },
                  { "dateImported", jsonDate (song.dateImported) },
                  { "loops", encodeArray (song.loops, encodeSavedLoop) },
                  { "practice", encodePracticeSettings (song.practice) },
                  { "mixes", encodeArray (song.mixes, encodeSavedMix) },
                  { "takes", encodeArray (song.takes, encodeTake) } };
    if (song.artworkFileName)
        object["artworkFileName"] = *song.artworkFileName;
    if (song.separation)
        object["separation"] = encodeSeparationRecord (*song.separation);
    if (song.mixer)
        object["mixer"] = encodeMixerState (*song.mixer);
    if (song.lastPracticed)
        object["lastPracticed"] = jsonDate (*song.lastPracticed);
    if (song.analysis)
        object["analysis"] = encodeSongAnalysis (*song.analysis);
    if (song.lyrics)
        object["lyrics"] = *song.lyrics;
    return object;
}

std::string encodeSongDocument (const Song& song)
{
    try
    {
        return encodeSong (song).dump (-1, ' ', false, json::error_handler_t::strict);
    }
    catch (const json::type_error& error)
    {
        throw EncodeError (std::string ("Cannot write the song document: ") + error.what());
    }
}

Song decodeSong (const json& document)
{
    const Fields f (document, "");
    const auto part = [] (auto decode)
    { return [decode] (const json& v, const std::string& p) { return decode (v, p); }; };

    Song song;
    song.id = f.required ("id", readUuid);
    song.title = f.required ("title", readString);
    song.artist = f.required ("artist", readString);
    song.album = f.required ("album", readString);
    song.durationSeconds = f.required ("durationSeconds", readDouble);
    song.sampleRate = f.required ("sampleRate", readDouble);
    song.sourceFileName = f.required ("sourceFileName", readString);
    song.originalPath = f.required ("originalPath", readString);
    song.artworkFileName = f.optional ("artworkFileName", readString);
    if (const auto* stems = f.find ("stems"))
        song.stems = decodeStemMap (*stems, f.pathOf ("stems"), readStringAt);
    song.separation = f.optional ("separation", part (decodeSeparationRecord));
    song.mixer = f.optional ("mixer", part (decodeMixerState));
    song.isFavorite = f.optional ("isFavorite", readBool).value_or (false);
    song.dateImported = f.required ("dateImported", readDate);
    song.lastPracticed = f.optional ("lastPracticed", readDate);
    if (const auto* loops = f.find ("loops"))
        song.loops = decodeArray (*loops, f.pathOf ("loops"), part (decodeSavedLoop));
    song.practice = f.optional ("practice", part (decodePracticeSettings)).value_or (PracticeSettings());
    if (const auto* mixes = f.find ("mixes"))
        song.mixes = decodeArray (*mixes, f.pathOf ("mixes"), part (decodeSavedMix));
    song.lyrics = f.optional ("lyrics", readString);
    song.analysis = f.optional ("analysis", part (decodeSongAnalysis));
    if (const auto* takes = f.find ("takes"))
        song.takes = decodeArray (*takes, f.pathOf ("takes"), part (decodeTake));
    return song;
}

Song decodeSongDocument (std::string_view utf8)
{
    json document;
    try
    {
        document = json::parse (utf8.begin(), utf8.end());
    }
    catch (const json::exception& error)
    {
        throw DecodeError (std::string ("Malformed song document: ") + error.what());
    }
    return decodeSong (document);
}

std::optional<Song> tryDecodeSongDocument (std::string_view utf8) noexcept
{
    try
    {
        return decodeSongDocument (utf8);
    }
    catch (...)
    {
        return std::nullopt;
    }
}
} // namespace gc::persist
