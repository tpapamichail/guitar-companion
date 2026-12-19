// Port of SongTakesTests (TakeTests.swift). Recording and playback of takes
// belong to other work packages.
#include <catch2/catch_test_macros.hpp>

#include "SampleSong.h"

#include "gc/persist/SongCodec.h"

TEST_CASE ("SongTakes: takes persist and older documents decode", "[domain][take][persist]")
{
    auto song = gc::test::sampleSong();
    const gc::Take take { gc::Uuid::random(), "Take 1", "takes/a.wav", gc::Date::fromUnix (5), 1, 3, 0.75 };
    song.takes = { take };
    const auto decoded = gc::persist::decodeSongDocument (gc::persist::encodeSongDocument (song));
    CHECK (decoded.takes == std::vector<gc::Take> { take });
    CHECK (decoded.takes[0].volume == 1);
    CHECK_FALSE (decoded.takes[0].isMuted);

    auto json = gc::persist::encodeSong (gc::test::sampleSong());
    json.erase ("takes");
    const auto old = gc::persist::decodeSong (json);
    CHECK (old.takes.empty());
    CHECK (song.nextTakeName ("Take") == "Take 2");
}

TEST_CASE ("SongTakes: older takes without timing decode with defaults", "[domain][take][persist]")
{
    const auto take = gc::persist::decodeTake (nlohmann::json::parse (
        R"({"id":"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee","name":"n","fileName":"f","date":1})"));
    CHECK (take.start == 0);
    CHECK (take.end == 0);
    CHECK (take.rate == 1);
    CHECK (take.volume == 1);
    CHECK_FALSE (take.isMuted);
    CHECK (take.date == gc::Date { 1 });
}
