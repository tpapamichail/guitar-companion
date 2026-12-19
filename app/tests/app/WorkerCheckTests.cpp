// `--gc-worker-check`: the packaged app's headless smoke test (WP20). The app
// starts, waits for the worker's hello through the embedded runtime, reports
// one line and exits with 0 (ready) or 1 (unavailable, startup error, timeout).
#include <catch2/catch_test_macros.hpp>

#include "gc/app/WorkerCheck.h"

using gc::app::WorkerCheck;
using gc::app::WorkerStatus;

namespace
{
juce::File cwd()
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-cwd");
}
} // namespace

TEST_CASE ("WorkerCheck: requested by its flag, with an optional report file", "[app][workercheck]")
{
    CHECK_FALSE (WorkerCheck::requested ({ "--gc-debug-root", "x" }, cwd()));

    const auto plain = WorkerCheck::requested ({ "--gc-worker-check" }, cwd());
    REQUIRE (plain.has_value());
    CHECK_FALSE (plain->report.has_value());

    const auto relative = WorkerCheck::requested ({ "--gc-worker-check", "out/check.txt" }, cwd());
    REQUIRE (relative.has_value());
    REQUIRE (relative->report.has_value());
    CHECK (*relative->report == cwd().getChildFile ("out/check.txt"));

    const auto absolute = cwd().getChildFile ("abs.txt").getFullPathName();
    const auto joined = WorkerCheck::requested ({ "--gc-worker-check=" + absolute }, cwd());
    REQUIRE (joined.has_value());
    REQUIRE (joined->report.has_value());
    CHECK (joined->report->getFullPathName() == absolute);

    // Another flag after it is not a report file.
    const auto followed = WorkerCheck::requested ({ "--gc-worker-check", "--gc-debug-root", "x" }, cwd());
    REQUIRE (followed.has_value());
    CHECK_FALSE (followed->report.has_value());
}

TEST_CASE ("WorkerCheck: waits while the worker connects, fails after the timeout", "[app][workercheck]")
{
    WorkerStatus connecting;
    CHECK_FALSE (WorkerCheck::evaluate (connecting, 10.0, 300.0).has_value());
    const auto late = WorkerCheck::evaluate (connecting, 300.5, 300.0);
    REQUIRE (late.has_value());
    CHECK (late->exitCode == 1);
    CHECK (late->line == "FAIL the worker did not answer within 300 s");
}

TEST_CASE ("WorkerCheck: a ready worker passes with its backend and devices", "[app][workercheck]")
{
    WorkerStatus ready;
    ready.state = WorkerStatus::State::ready;
    ready.info.protocolVersion = 1;
    ready.info.backend = "torch";
    ready.info.device = "cpu";
    ready.info.devices = { "cpu", "cuda:0" };
    const auto result = WorkerCheck::evaluate (ready, 3.0, 300.0);
    REQUIRE (result.has_value());
    CHECK (result->exitCode == 0);
    CHECK (result->line == "ready protocol=1 backend=torch device=cpu devices=cpu,cuda:0");

    ready.info.backend.reset();
    ready.info.devices.clear();
    CHECK (WorkerCheck::evaluate (ready, 3.0, 300.0)->line == "ready protocol=1 backend=unknown device=cpu devices=");
}

TEST_CASE ("WorkerCheck: an unavailable worker or a backend startup error fails", "[app][workercheck]")
{
    WorkerStatus unavailable;
    unavailable.state = WorkerStatus::State::unavailable;
    unavailable.message = "No worker runtime";
    const auto missing = WorkerCheck::evaluate (unavailable, 1.0, 300.0);
    REQUIRE (missing.has_value());
    CHECK (missing->exitCode == 1);
    CHECK (missing->line == "FAIL No worker runtime");

    WorkerStatus broken;
    broken.state = WorkerStatus::State::ready;
    broken.info.protocolVersion = 1;
    broken.info.startupError = "No module named torch";
    const auto failed = WorkerCheck::evaluate (broken, 1.0, 300.0);
    REQUIRE (failed.has_value());
    CHECK (failed->exitCode == 1);
    CHECK (failed->line == "FAIL No module named torch");
}
