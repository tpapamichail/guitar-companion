// Port of GuitarInputSessionTests.swift. The Swift tests drive a GuitarRig with
// an offline input; here a fake SessionInput records what the session does.
#include <catch2/catch_test_macros.hpp>

#include "gc/studio/InputSession.h"

#include <memory>
#include <stdexcept>

using gc::studio::InputSession;
using gc::studio::SessionInput;
using Purpose = InputSession::Purpose;

namespace
{
struct NoInput : std::runtime_error
{
    NoInput() : std::runtime_error ("No audio input is available.") {}
};

struct FakeInput final : SessionInput
{
    void start() override
    {
        if (failStart)
            throw NoInput();
        running = true;
    }
    void stop() override { running = false; }
    void detachCapture() override { capturing = false; }
    void detachTuner() override { tuning = false; }

    bool running = false;
    bool capturing = true;
    bool tuning = true;
    bool failStart = false;
};
} // namespace

TEST_CASE ("InputSession: ending a take releases automatically opened input and tuner", "[studio][input]")
{
    InputSession session;
    auto input = std::make_shared<FakeInput>();
    const auto opened = session.open (Purpose::take, [&] { return input; });
    CHECK (opened == input);
    CHECK_FALSE (session.isManual());
    CHECK (input->running);
    session.endTake();
    CHECK_FALSE (input->running);
    CHECK (session.input() == nullptr);
    CHECK_FALSE (input->capturing);
    CHECK_FALSE (input->tuning);
    session.endTake();
    CHECK (session.input() == nullptr);
}

TEST_CASE ("InputSession: manual input survives a take until explicitly closed", "[studio][input]")
{
    InputSession session;
    auto input = std::make_shared<FakeInput>();
    session.open (Purpose::manual, [&] { return input; });
    const auto reused = session.open (Purpose::take, []() -> std::shared_ptr<SessionInput> { throw NoInput(); });
    CHECK (reused == input);
    session.endTake();
    CHECK (input->running);
    CHECK (session.input() == input);
    CHECK (session.isManual());
    CHECK_FALSE (input->capturing);
    CHECK (input->tuning);
    session.close();
    CHECK_FALSE (input->running);
    CHECK_FALSE (input->tuning);
    CHECK (session.input() == nullptr);
}

TEST_CASE ("InputSession: stopping while waiting for permission cannot open the mic later", "[studio][input]")
{
    InputSession session;
    auto input = std::make_shared<FakeInput>();
    const auto opened = session.open (Purpose::take,
                                      [&]
                                      {
                                          CHECK (session.isOpeningForTake());
                                          session.endTake();
                                          return input;
                                      });
    CHECK (opened == nullptr);
    CHECK (session.input() == nullptr);
    CHECK_FALSE (session.isOpeningForTake());
    CHECK_FALSE (input->running);
}

TEST_CASE ("InputSession: denied or failed open does not leave a recording pending", "[studio][input]")
{
    InputSession session;
    session.open (Purpose::take, [] { return std::shared_ptr<SessionInput>(); });
    CHECK_FALSE (session.isOpeningForTake());
    CHECK_THROWS_AS (session.open (Purpose::take, []() -> std::shared_ptr<SessionInput> { throw NoInput(); }), NoInput);
    CHECK (session.input() == nullptr);
    CHECK_FALSE (session.isOpeningForTake());
    auto failing = std::make_shared<FakeInput>();
    failing->failStart = true;
    CHECK_THROWS_AS (session.open (Purpose::take, [&] { return failing; }), NoInput);
    CHECK_FALSE (session.isOpeningForTake());
    const auto retry = session.open (Purpose::take, [] { return std::make_shared<FakeInput>(); });
    CHECK (retry != nullptr);
    session.endTake();
}

TEST_CASE ("InputSession: a second open while one is pending is refused", "[studio][input]")
{
    InputSession session;
    const auto first = session.beginOpen (Purpose::take);
    REQUIRE (first.token.has_value());
    CHECK (session.isOpeningForTake());
    const auto second = session.beginOpen (Purpose::manual);
    CHECK_FALSE (second.token.has_value());
    CHECK (second.existing == nullptr);
    auto input = std::make_shared<FakeInput>();
    CHECK (session.completeOpen (*first.token, input) == input);
    CHECK_FALSE (session.isOpeningForTake());
    const auto third = session.beginOpen (Purpose::manual);
    CHECK (third.existing == input);
    CHECK_FALSE (third.token.has_value());
}

TEST_CASE ("InputSession: a stale token from before close cannot open the input", "[studio][input]")
{
    InputSession session;
    const auto request = session.beginOpen (Purpose::manual);
    REQUIRE (request.token.has_value());
    session.close();
    auto input = std::make_shared<FakeInput>();
    CHECK (session.completeOpen (*request.token, input) == nullptr);
    CHECK_FALSE (input->running);
    // A new request is not blocked by the stale one, and failOpen of the stale one changes nothing.
    const auto fresh = session.beginOpen (Purpose::take);
    REQUIRE (fresh.token.has_value());
    session.failOpen (*request.token);
    CHECK (session.isOpeningForTake());
    session.failOpen (*fresh.token);
    CHECK_FALSE (session.isOpeningForTake());
}
