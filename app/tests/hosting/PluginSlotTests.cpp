// PluginSlot: the rig's plug-in insert, with the gc_test_plugin VST3.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "HostingTestSupport.h"

#include "gc/hosting/PluginSlot.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

using Catch::Approx;
using gc::hosting::PluginSlot;

namespace
{
struct Stereo
{
    std::vector<float> left, right;

    explicit Stereo (int frames, float value = 0.5f) : left (static_cast<std::size_t> (frames), value),
                                                      right (static_cast<std::size_t> (frames), -value) {}
};
} // namespace

TEST_CASE ("PluginSlot: an empty slot passes the signal through", "[hosting][plugin]")
{
    PluginSlot slot;
    slot.prepare (48000, 256);
    CHECK (slot.isEmpty());
    CHECK (slot.latencySamples() == 0);
    Stereo block (256);
    slot.process (block.left.data(), block.right.data(), 256);
    CHECK (block.left[100] == 0.5f);
    CHECK (block.right[100] == -0.5f);
}

TEST_CASE ("PluginSlot: a loaded plug-in processes both channels", "[hosting][plugin]")
{
    PluginSlot slot;
    slot.prepare (48000, 256);
    REQUIRE (slot.load (gc::test::makeTestGainPlugin (0.5f)));
    REQUIRE (slot.instance() != nullptr);
    CHECK (slot.instance()->getName() == "GC Test Gain");
    CHECK (slot.instance()->getTotalNumInputChannels() == 2);

    Stereo block (256);
    slot.process (block.left.data(), block.right.data(), 256);
    CHECK (block.left[100] == Approx (0.25f));
    CHECK (block.right[100] == Approx (-0.25f));

    SECTION ("blocks longer than prepared are split")
    {
        Stereo longBlock (1000);
        slot.process (longBlock.left.data(), longBlock.right.data(), 1000);
        CHECK (longBlock.left[999] == Approx (0.25f));
        CHECK (longBlock.right[600] == Approx (-0.25f));
    }

    SECTION ("parameter changes apply to later blocks")
    {
        slot.instance()->getParameters()[0]->setValueNotifyingHost (1.0f); // gain 2
        Stereo next (256);
        slot.process (next.left.data(), next.right.data(), 256);
        CHECK (next.left[10] == Approx (1.0f));
    }

    SECTION ("clearing restores the dry signal")
    {
        slot.clear();
        CHECK (slot.isEmpty());
        Stereo next (256);
        slot.process (next.left.data(), next.right.data(), 256);
        CHECK (next.left[10] == 0.5f);
    }
}

TEST_CASE ("PluginSlot: a plug-in loaded before prepare is prepared with the slot", "[hosting][plugin]")
{
    PluginSlot slot;
    REQUIRE (slot.load (gc::test::makeTestGainPlugin (0.5f, 44100, 64)));
    slot.prepare (48000, 512);
    CHECK (slot.instance()->getSampleRate() == 48000);
    CHECK (slot.instance()->getBlockSize() == 512);
    Stereo block (512);
    slot.process (block.left.data(), block.right.data(), 512);
    CHECK (block.left[500] == Approx (0.25f));
}

TEST_CASE ("PluginSlot: hot swapping while another thread processes", "[hosting][plugin]")
{
    PluginSlot slot;
    slot.prepare (48000, 128);
    std::atomic<bool> stop { false };
    std::atomic<int> wrong { 0 }, blocks { 0 };
    std::thread audio ([&]
                       {
                           Stereo block (128);
                           while (! stop)
                           {
                               std::fill (block.left.begin(), block.left.end(), 0.5f);
                               slot.process (block.left.data(), block.right.data(), 128);
                               // Dry (0.5) or one of the gains 0.5 / 1.5: never anything else.
                               const auto v = block.left[64];
                               if (std::abs (v - 0.5f) > 1e-4f && std::abs (v - 0.25f) > 1e-4f
                                   && std::abs (v - 0.75f) > 1e-4f)
                                   ++wrong;
                               ++blocks;
                           }
                       });
    for (int i = 0; i < 12; ++i)
    {
        if (i % 3 == 2)
            slot.clear();
        else
            REQUIRE (slot.load (gc::test::makeTestGainPlugin (i % 2 == 0 ? 0.5f : 1.5f, 48000, 128)));
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    stop = true;
    audio.join();
    CHECK (wrong == 0);
    CHECK (blocks > 0);
}
