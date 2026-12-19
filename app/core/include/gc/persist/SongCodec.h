#pragma once

#include "gc/domain/Song.h"
#include "gc/persist/JsonFields.h"
#include "gc/persist/JsonNumbers.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>

/** The song document codec, compatible both ways with the Swift app's Codable
    types (docs/JUCE_PORT_PLAN.md §4.2):

    * Encoding writes exactly the keys Swift's synthesized encoders write: every
      non-optional property, optionals only when present. Floats are written
      with their shortest decimal, dates as seconds since 2001, UUIDs upper-case.
      Non-finite numbers and invalid UTF-8 throw EncodeError.
    * Decoding enforces the same required keys, types and raw values as Swift's
      decoders; a failure anywhere makes the whole document undecodable (the
      Swift app hides such songs, and the library skips them too). Unknown keys
      are ignored; optional keys may be null.

    Deviation: Int fields accept the 32-bit range only (Swift: 64-bit). */
namespace gc::persist
{
nlohmann::json encodeSong (const Song& song);
/** Compact UTF-8 JSON, as stored in `songs.document`. */
std::string encodeSongDocument (const Song& song);

Song decodeSong (const nlohmann::json& document);
/** @throws DecodeError for malformed JSON as well. */
Song decodeSongDocument (std::string_view utf8);
/** nullopt for any document the Swift app could not read. */
std::optional<Song> tryDecodeSongDocument (std::string_view utf8) noexcept;

// Parts, also used where these values are stored on their own.
nlohmann::json encodeSeparationRecord (const SeparationRecord& record);
SeparationRecord decodeSeparationRecord (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeChannelState (const ChannelState& channel);
ChannelState decodeChannelState (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeMixerState (const MixerState& mixer);
MixerState decodeMixerState (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeSavedLoop (const SavedLoop& loop);
SavedLoop decodeSavedLoop (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodePracticeSettings (const PracticeSettings& settings);
PracticeSettings decodePracticeSettings (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeSavedMix (const SavedMix& mix);
SavedMix decodeSavedMix (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeTake (const Take& take);
Take decodeTake (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeMusicalKey (const MusicalKey& key);
MusicalKey decodeMusicalKey (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeChord (const Chord& chord);
/** Accepts the legacy `{"root", "isMinor"}` form when `quality` is absent. */
Chord decodeChord (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeChordSegment (const ChordSegment& segment);
ChordSegment decodeChordSegment (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeMeterEstimate (const MeterEstimate& estimate);
MeterEstimate decodeMeterEstimate (const nlohmann::json& value, const std::string& path = {});
nlohmann::json encodeSongAnalysis (const SongAnalysis& analysis);
SongAnalysis decodeSongAnalysis (const nlohmann::json& value, const std::string& path = {});
} // namespace gc::persist
