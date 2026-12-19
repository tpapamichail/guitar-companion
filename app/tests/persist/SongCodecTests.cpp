// New tests for the Swift-compatible song document codec (plan §4.2). The golden
// files under fixtures/golden were written by the real Swift encoder
// (app/tools/swift-compat); the files under golden/cpp were written by this codec
// and are decoded by the Swift types in `swift-compat verify`.
#include <catch2/catch_test_macros.hpp>

#include "persist/GoldenFiles.h"

#include "gc/persist/SongCodec.h"

#include <cmath>
#include <limits>

using namespace gc;
using namespace gc::persist;
using nlohmann::json;

namespace
{
Uuid uuid (const char* text) { return *Uuid::parse (text); }

json golden (const std::string& name)
{
    const auto bytes = test::readGolden (name);
    REQUIRE_FALSE (bytes.empty());
    return json::parse (bytes);
}

/** `document` with the key at `path` removed, or replaced when `replacement` is given. */
json editing (json document, const json& path, const json* replacement)
{
    json* node = &document;
    for (std::size_t i = 0; i + 1 < path.size(); ++i)
        node = path[i].is_string() ? &(*node)[path[i].get<std::string>()] : &(*node)[path[i].get<std::size_t>()];
    const auto key = path.back().get<std::string>();
    if (replacement != nullptr)
        (*node)[key] = *replacement;
    else
        node->erase (key);
    return document;
}

bool decodes (const json& document)
{
    try
    {
        decodeSong (document);
        return true;
    }
    catch (const DecodeError&)
    {
        return false;
    }
}

Song minimalSong()
{
    Song song;
    song.id = uuid ("6F1C2D3E-0000-4000-8000-000000000001");
    song.title = "T";
    song.sourceFileName = "source.wav";
    song.originalPath = "/x.wav";
    song.durationSeconds = 3;
    song.sampleRate = 44100;
    return song;
}

/** Checks a C++-written fixture is current (or rewrites it with GC_UPDATE_GOLDEN=1). */
void checkCppGolden (const std::string& name, const std::string& written)
{
    if (test::updatingGolden())
        test::writeGolden (name, written);
    CHECK (test::readGolden (name) == written);
}
} // namespace

TEST_CASE ("SongCodec: decodes the Swift-written full song", "[persist][codec]")
{
    for (const auto* name : { "song-full.json", "song-full.compact.json" })
    {
        INFO (name);
        const auto song = decodeSong (golden (name));
        CHECK (song.id.upperString() == "11111111-2222-4333-8444-555555555555");
        CHECK (song.title == "Τίτλος \"quoted\" ü 🎸");
        CHECK (song.artist == "A\\B");
        CHECK (song.album == "Al");
        CHECK (song.durationSeconds == 180.5);
        CHECK (song.sampleRate == 44100);
        CHECK (song.sourceFileName == "source.mp3");
        CHECK (song.originalPath == "/x/y.mp3");
        CHECK (song.artworkFileName == "artwork.jpg");
        CHECK (song.dateImported == Date { 700000000.25 });
        CHECK (song.lastPracticed == Date { 700000200 });
        CHECK (song.isFavorite);
        CHECK (song.stems == std::map<StemKind, std::string> { { StemKind::vocals, "stems/abc/vocals.wav" },
                                                                { StemKind::instrumental, "stems/abc/instrumental.wav" } });
        REQUIRE (song.separation.has_value());
        CHECK (song.separation->modelID == "zfturbo-vocals-v1");
        CHECK (song.separation->modelName == "M");
        CHECK (song.separation->quality == QualityTier::balanced);
        CHECK (song.separation->date == Date { 700000100 });
        CHECK (song.separation->elapsedSeconds == 2.07);

        REQUIRE (song.mixer.has_value());
        const auto& mixer = *song.mixer;
        CHECK (mixer[StemKind::vocals] == ChannelState { 0.7f, 0, true, false });
        CHECK (mixer[StemKind::instrumental] == ChannelState { 1, -0.25f, false, true });
        CHECK (mixer.masterVolume == 0.9f);
        CHECK_FALSE (mixer.vocalLeveling);
        CHECK (mixer.stabilizeBacking);

        REQUIRE (song.loops.size() == 2);
        CHECK (song.loops[0].id.upperString() == "AAAAAAAA-0000-4000-8000-000000000001");
        CHECK (song.loops[0].name == "Loop 1");
        CHECK (song.loops[0].region == LoopRegion::unchecked (8, 16));
        CHECK (song.loops[1].region == LoopRegion::unchecked (30.125, 42.5));

        CHECK (song.practice == PracticeSettings { 0.75f, -2, true, 1, 0.1f });

        REQUIRE (song.mixes.size() == 2);
        CHECK (song.mixes[0].name == "Mix 1");
        CHECK (song.mixes[0].channels.at (StemKind::vocals) == ChannelState { 0.3f, 0.5f, false, false });
        CHECK (song.mixes[0].stabilizeBacking == true);
        CHECK (song.mixes[0].vocalLeveling == false);
        CHECK (song.mixes[1].masterVolume == 0.8f);
        CHECK (song.mixes[1].channels.at (StemKind::instrumental) == ChannelState { 2, -1, true, true });
        CHECK_FALSE (song.mixes[1].stabilizeBacking.has_value());
        CHECK_FALSE (song.mixes[1].vocalLeveling.has_value());

        REQUIRE (song.analysis.has_value());
        const auto& analysis = *song.analysis;
        CHECK (analysis.version == 5);
        CHECK (analysis.stemsFolder == "stems/abc");
        CHECK (analysis.detectedBPM == 120);
        CHECK (analysis.bpmConfidence == 0.9);
        CHECK (analysis.detectedFirstBeat == 0.5);
        CHECK (analysis.detectedBeats == std::vector<double> { 0.5, 1, 1.5 });
        CHECK (analysis.detectedKey == MusicalKey (7, false));
        CHECK (analysis.keyConfidence == 0.8);
        REQUIRE (analysis.chords.size() == 4);
        CHECK (analysis.chords[0] == ChordSegment { 0, 2, Chord (7, Chord::Quality::major), 0.7 });
        CHECK (analysis.chords[1] == ChordSegment { 2, 4, Chord (0, Chord::Quality::majorSeventh, 4), 0.6 });
        CHECK (analysis.chords[2] == ChordSegment { 4, 5, std::nullopt, 0.1 });
        CHECK (analysis.chords[3] == ChordSegment { 5, 6, Chord (9, Chord::Quality::minorSeventh), 0.45 });
        CHECK (analysis.detectedMeter == MeterEstimate { Meter::sixEight, 1, 3, 0.4 });
        CHECK (analysis.meterOverride == Meter::nine2232);
        CHECK (analysis.bpmOverride == 96.0);
        CHECK (analysis.firstBeatOverride == 0.25);
        CHECK (analysis.keyOverride == MusicalKey (4, true));
        CHECK (analysis.barOffset == 2);

        CHECK (song.lyrics == "[00:01.00]Hello\n[00:02.50]Κόσμε \\ / \"end\"");
        REQUIRE (song.takes.size() == 1);
        const auto& take = song.takes[0];
        CHECK (take.id.upperString() == "CCCCCCCC-0000-4000-8000-000000000001");
        CHECK (take.name == "Take 1");
        CHECK (take.fileName == "takes/CCCCCCCC-0000-4000-8000-000000000001.wav");
        CHECK (take.date == Date { 700000300 });
        CHECK (take.start == 1.5);
        CHECK (take.end == 9.25);
        CHECK (take.rate == 0.75);
        CHECK (take.volume == 0.5f);
        CHECK (take.isMuted);
    }
}

TEST_CASE ("SongCodec: writes the same JSON as the Swift encoder", "[persist][codec]")
{
    const auto swift = golden ("song-full.compact.json");
    const auto written = json::parse (encodeSongDocument (decodeSong (swift)));
    // Same keys everywhere, same values (numbers compare by value: 44100 == 44100.0).
    CHECK (written == swift);
    CHECK (json::parse (encodeSongDocument (decodeSong (golden ("song-full.json")))) == swift);
}

TEST_CASE ("SongCodec: C++-written golden files are current", "[persist][codec][golden]")
{
    checkCppGolden ("cpp/song-full.json", encodeSongDocument (decodeSong (golden ("song-full.json"))));
    checkCppGolden ("cpp/song-legacy-minimal.json", encodeSongDocument (decodeSong (golden ("song-legacy-minimal.json"))));
}

TEST_CASE ("SongCodec: required and nullable keys match the Swift decoder", "[persist][codec]")
{
    const auto document = golden ("song-full.compact.json");
    const auto table = golden ("song-full.keys.json");
    REQUIRE (table.size() > 100);
    const json null;
    for (const auto& row : table)
    {
        INFO (row["path"].dump());
        CHECK (decodes (editing (document, row["path"], nullptr)) == row["removable"].get<bool>());
        CHECK (decodes (editing (document, row["path"], &null)) == row["nullable"].get<bool>());
    }
}

TEST_CASE ("SongCodec: legacy minimal documents decode with defaults", "[persist][codec]")
{
    const auto song = decodeSong (golden ("song-legacy-minimal.json"));
    CHECK (song.title == "Old");
    CHECK (song.originalPath == "/x.wav");
    CHECK (song.dateImported == Date { 0 });
    CHECK (song.stems.empty());
    CHECK_FALSE (song.isFavorite);
    CHECK (song.loops.empty());
    CHECK (song.practice == PracticeSettings());
    CHECK (song.mixes.empty());
    CHECK (song.takes.empty());
    CHECK_FALSE (song.mixer.has_value());
    CHECK_FALSE (song.lyrics.has_value());
    REQUIRE (song.analysis.has_value());
    CHECK (song.analysis->version == 1);
    CHECK_FALSE (song.analysis->detectedBeats.has_value());
    REQUIRE (song.analysis->chords.size() == 1);
    CHECK (song.analysis->chords[0].chord == Chord (9, Chord::Quality::minor));
    CHECK (song.analysis->chords[0].chord->name() == "Am");
}

TEST_CASE ("SongCodec: a song round-trips unchanged", "[persist][codec]")
{
    const auto full = decodeSong (golden ("song-full.json"));
    CHECK (decodeSongDocument (encodeSongDocument (full)) == full);
    const auto minimal = minimalSong();
    CHECK (decodeSongDocument (encodeSongDocument (minimal)) == minimal);
}

TEST_CASE ("SongCodec: optional keys are omitted, collections always written", "[persist][codec]")
{
    const auto document = encodeSong (minimalSong());
    for (const auto* key : { "artworkFileName", "separation", "mixer", "lastPracticed", "analysis", "lyrics" })
        CHECK_FALSE (document.contains (key));
    CHECK (document.at ("stems") == json::object());
    CHECK (document.at ("loops") == json::array());
    CHECK (document.at ("mixes") == json::array());
    CHECK (document.at ("takes") == json::array());
    CHECK (document.at ("isFavorite") == false);
    CHECK (document.at ("practice")
           == json::parse (R"({"rate":1,"pitchSemitones":0,"metronome":false,"countInBars":0,"clickVolume":0.8})"));
}

TEST_CASE ("SongCodec: floats are written with their shortest decimal", "[persist][codec]")
{
    auto song = minimalSong();
    song.mixer = MixerState ({ StemKind::vocals });
    (*song.mixer)[StemKind::vocals].volume = 0.7f;
    song.practice.rate = 0.1f;
    const auto text = encodeSongDocument (song);
    CHECK (text.find ("\"volume\":0.7") != std::string::npos);
    CHECK (text.find ("\"rate\":0.1") != std::string::npos);
    CHECK (text.find ("0.699999988") == std::string::npos);
}

TEST_CASE ("SongCodec: non-finite numbers are refused", "[persist][codec]")
{
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    auto song = minimalSong();
    song.durationSeconds = nan;
    CHECK_THROWS_AS (encodeSongDocument (song), EncodeError);

    song = minimalSong();
    song.mixer = MixerState ({ StemKind::vocals });
    (*song.mixer)[StemKind::vocals].pan = std::numeric_limits<float>::infinity();
    CHECK_THROWS_AS (encodeSongDocument (song), EncodeError);

    song = minimalSong();
    song.dateImported = Date { nan };
    CHECK_THROWS_AS (encodeSongDocument (song), EncodeError);

    song = minimalSong();
    SongAnalysis analysis;
    analysis.detectedBeats = std::vector<double> { 0.5, nan };
    song.analysis = analysis;
    CHECK_THROWS_AS (encodeSongDocument (song), EncodeError);
}

TEST_CASE ("SongCodec: invalid UTF-8 is refused", "[persist][codec]")
{
    auto song = minimalSong();
    song.title = "bad \xC3";
    CHECK_THROWS_AS (encodeSongDocument (song), EncodeError);
}

TEST_CASE ("SongCodec: dates are seconds since 2001", "[persist][codec]")
{
    auto song = minimalSong();
    song.dateImported = Date::fromUnix (1000);
    song.lastPracticed = Date::fromUnix (978307200.5);
    const auto document = encodeSong (song);
    CHECK (document.at ("dateImported").get<double>() == 1000.0 - 978307200.0);
    CHECK (document.at ("lastPracticed").get<double>() == 0.5);
}

TEST_CASE ("SongCodec: UUIDs are written upper-case and read in either case", "[persist][codec]")
{
    auto song = minimalSong();
    song.id = uuid ("abcdef01-2345-4678-89ab-cdef01234567");
    song.takes.push_back (Take { uuid ("abcdef01-0000-4000-8000-000000000001"), "Take 1", "takes/x.wav", Date { 1 } });
    const auto document = encodeSong (song);
    CHECK (document.at ("id") == "ABCDEF01-2345-4678-89AB-CDEF01234567");
    CHECK (document.at ("takes")[0].at ("id") == "ABCDEF01-0000-4000-8000-000000000001");

    auto lower = document;
    lower["id"] = "abcdef01-2345-4678-89ab-cdef01234567";
    CHECK (decodeSong (lower).id == song.id);
    lower["id"] = "ABCDEF01234546788 9ABCDEF01234567";
    CHECK_FALSE (decodes (lower));
}

TEST_CASE ("SongCodec: unknown keys are ignored", "[persist][codec]")
{
    auto document = golden ("song-full.compact.json");
    document["futureKey"] = json::object ({ { "a", 1 } });
    document["mixer"]["channels"]["vocals"]["futureFlag"] = true;
    document["analysis"]["chords"][0]["chord"]["extra"] = "x";
    document["takes"][0]["futureKey"] = nullptr;
    CHECK (decodeSong (document) == decodeSong (golden ("song-full.compact.json")));
}

TEST_CASE ("SongCodec: values Swift rejects make the document undecodable", "[persist][codec]")
{
    const auto document = golden ("song-full.compact.json");
    const auto rejects = [&document] (const json& path, const json& value)
    {
        INFO (path.dump() << " = " << value.dump());
        CHECK_FALSE (decodes (editing (document, path, &value)));
    };
    rejects ({ "stems", "bogus" }, "stems/abc/bogus.wav");
    rejects ({ "mixer", "channels", "bogus" }, json::parse (R"({"volume":1,"pan":0,"isMuted":false,"isSoloed":false})"));
    rejects ({ "mixer", "channels" }, json::array());
    rejects ({ "separation", "quality" }, "ultra");
    rejects ({ "analysis", "meterOverride" }, "fiveFour");
    rejects ({ "analysis", "detectedMeter", "meter" }, "fiveFour");
    rejects ({ "practice", "countInBars" }, 1.5);
    rejects ({ "practice", "metronome" }, 1);
    rejects ({ "practice", "rate" }, 1e300);
    rejects ({ "practice", "rate" }, "1");
    rejects ({ "isFavorite" }, "true");
    rejects ({ "dateImported" }, "2001-01-01");
    rejects ({ "loops" }, json::object());
    rejects ({ "takes" }, json::array ({ nullptr }));
    rejects ({ "analysis", "detectedBeats" }, json::array ({ 1, nullptr }));
    rejects ({ "analysis", "barOffset" }, 2.5);
    rejects ({ "title" }, 5);

    const auto accepts = [&document] (const json& path, const json& value)
    {
        INFO (path.dump() << " = " << value.dump());
        CHECK (decodes (editing (document, path, &value)));
    };
    accepts ({ "practice", "countInBars" }, 2.0);
    accepts ({ "analysis", "version" }, 5.0);
    accepts ({ "stems" }, nullptr);
}

TEST_CASE ("SongCodec: whole-document failures", "[persist][codec]")
{
    CHECK_FALSE (tryDecodeSongDocument ("").has_value());
    CHECK_FALSE (tryDecodeSongDocument ("not json").has_value());
    CHECK_FALSE (tryDecodeSongDocument ("[]").has_value());
    CHECK_FALSE (tryDecodeSongDocument ("{}").has_value());
    CHECK_FALSE (tryDecodeSongDocument (test::readGolden ("song-full.compact.json") + "}").has_value());
    CHECK_THROWS_AS (decodeSongDocument ("{"), DecodeError);
    CHECK (tryDecodeSongDocument (test::readGolden ("song-full.compact.json")).has_value());
}

TEST_CASE ("SongCodec: chords normalise like Swift, keys and loops do not", "[persist][codec]")
{
    const auto chord = decodeChord (json::parse (R"({"root":14,"quality":"m","bass":2})"));
    CHECK (chord.root() == 2);
    CHECK_FALSE (chord.bass().has_value());
    CHECK (decodeChord (json::parse (R"({"root":1,"quality":null,"isMinor":true})")) == Chord (1, true));
    CHECK_THROWS_AS (decodeChord (json::parse (R"({"root":1,"quality":"dim"})")), DecodeError);
    CHECK_THROWS_AS (decodeChord (json::parse (R"({"root":1})")), DecodeError);
    CHECK (encodeChord (Chord (0, Chord::Quality::major)) == json::parse (R"({"root":0,"quality":""})"));

    CHECK (decodeMusicalKey (json::parse (R"({"tonic":14,"isMinor":false})")).tonic == 14);
    const auto loop = decodeSavedLoop (json::parse (R"({"id":"AAAAAAAA-0000-4000-8000-000000000001","name":"x","region":{"start":5,"end":1}})"));
    CHECK (loop.region.start() == 5);
    CHECK (loop.region.end() == 1);
}
