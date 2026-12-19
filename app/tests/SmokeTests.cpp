// WP0 smoke tests: every third-party dependency links and works on this OS.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>
#include <pffft/pffft.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <sqlite3.h>

#include <cmath>
#include <string>
#include <vector>

TEST_CASE ("JUCE reports version 8", "[smoke]")
{
    CHECK (juce::SystemStats::getJUCEVersion().startsWith ("JUCE v8."));
}

TEST_CASE ("SQLite amalgamation is 3.55.0 and serialized", "[smoke]")
{
    CHECK (std::string (sqlite3_libversion()) == "3.55.0");
    CHECK (sqlite3_threadsafe() == 1);

    sqlite3* db = nullptr;
    REQUIRE (sqlite3_open (":memory:", &db) == SQLITE_OK);
    CHECK (sqlite3_exec (db, "CREATE TABLE t (x INTEGER); INSERT INTO t VALUES (42);",
                         nullptr, nullptr, nullptr)
           == SQLITE_OK);
    sqlite3_close (db);
}

TEST_CASE ("Signalsmith Stretch instantiates and processes a block", "[smoke]")
{
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    stretch.presetDefault (2, 48000.0f);
    CHECK (stretch.inputLatency() > 0);
    CHECK (stretch.outputLatency() > 0);

    std::vector<float> inLeft (512, 0.0f), inRight (512, 0.0f);
    std::vector<float> outLeft (512, 1.0f), outRight (512, 1.0f);
    std::vector<float*> in { inLeft.data(), inRight.data() };
    std::vector<float*> out { outLeft.data(), outRight.data() };
    stretch.process (in.data(), 512, out.data(), 512);
    CHECK (std::abs (outLeft[100]) < 1.0e-6f);
}

TEST_CASE ("pffft real 1024-point round trip restores the signal", "[smoke]")
{
    constexpr int n = 1024;
    PFFFT_Setup* setup = pffft_new_setup (n, PFFFT_REAL);
    REQUIRE (setup != nullptr);

    auto* input = static_cast<float*> (pffft_aligned_malloc (n * sizeof (float)));
    auto* spectrum = static_cast<float*> (pffft_aligned_malloc (n * sizeof (float)));
    auto* output = static_cast<float*> (pffft_aligned_malloc (n * sizeof (float)));
    for (int i = 0; i < n; ++i)
        input[i] = std::sin (0.05f * static_cast<float> (i)) + 0.25f;

    pffft_transform_ordered (setup, input, spectrum, nullptr, PFFFT_FORWARD);
    // Ordered real output: spectrum[0] is DC (sum of samples, unscaled).
    CHECK_THAT (spectrum[0], Catch::Matchers::WithinAbs (n * 0.25 + 0.0, 20.0));
    pffft_transform_ordered (setup, spectrum, output, nullptr, PFFFT_BACKWARD);

    float maxError = 0.0f;
    for (int i = 0; i < n; ++i)
        maxError = std::max (maxError, std::abs (output[i] / n - input[i]));
    CHECK (maxError < 1.0e-5f);

    pffft_aligned_free (output);
    pffft_aligned_free (spectrum);
    pffft_aligned_free (input);
    pffft_destroy_setup (setup);
}

TEST_CASE ("nlohmann/json parses and dumps", "[smoke]")
{
    const auto doc = nlohmann::json::parse (R"({"title":"Song","bpm":120.5})");
    CHECK (doc.at ("title") == "Song");
    CHECK (doc.dump() == R"({"bpm":120.5,"title":"Song"})");
}
