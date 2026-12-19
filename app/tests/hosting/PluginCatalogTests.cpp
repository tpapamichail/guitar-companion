// PluginCatalog + PluginScanProcess: out-of-process scanning, the plugins.xml
// cache, references and instances. The scanner is gc_plugin_scan_helper, which
// runs PluginScanProcess::runChild like the app does (and crashes or hangs on
// request, to prove that a bad plug-in cannot take the host down).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_vector.hpp>

#include "HostingTestSupport.h"
#include "support/AudioTestSupport.h"

#include "gc/hosting/PluginCatalog.h"
#include "gc/hosting/PluginScanProcess.h"

#include <algorithm>

using gc::hosting::PluginCatalog;
namespace PluginScanProcess = gc::hosting::PluginScanProcess;

namespace
{
bool containsName (const std::vector<juce::PluginDescription>& plugins, const juce::String& name)
{
    return std::any_of (plugins.begin(), plugins.end(), [&] (const auto& d) { return d.name == name; });
}
} // namespace

TEST_CASE ("PluginScanProcess: the child side ignores other command lines", "[hosting][scan]")
{
    CHECK_FALSE (PluginScanProcess::runChild ({}).has_value());
    CHECK_FALSE (PluginScanProcess::runChild ({ "--debug-root", "/tmp" }).has_value());
    CHECK (PluginScanProcess::runChild ({ PluginScanProcess::flag, "VST3" }) == 1);
}

TEST_CASE ("PluginScanProcess: the child side writes what it found", "[hosting][scan]")
{
    gc::test::TempDirectory dir;
    const auto result = dir / "found.xml";
    const auto code = PluginScanProcess::runChild (
        { PluginScanProcess::flag, "VST3", gc::test::testPluginBundle().getFullPathName(), result.getFullPathName() });
    CHECK (code == 0);
    const auto xml = juce::parseXML (result);
    REQUIRE (xml != nullptr);
    CHECK (xml->getNumChildElements() == 1);
    CHECK (PluginScanProcess::runChild ({ PluginScanProcess::flag, "NoSuchFormat", "x", result.getFullPathName() })
           == 1);
}

TEST_CASE ("PluginScanProcess: scanning in a child process", "[hosting][scan]")
{
    const auto bundle = gc::test::testPluginBundle().getFullPathName();
    auto outcome = PluginScanProcess::scan (gc::test::pluginScanner(), "VST3", bundle);
    REQUIRE (outcome.status == PluginScanProcess::Outcome::Status::scanned);
    REQUIRE (outcome.found.size() == 1);
    CHECK (outcome.found[0].name == "GC Test Gain");
    CHECK (outcome.found[0].pluginFormatName == "VST3");

    outcome = PluginScanProcess::scan (gc::test::pluginScanner(), "VST3", "/nowhere/crash-me.vst3");
    CHECK (outcome.status == PluginScanProcess::Outcome::Status::failed);

    outcome = PluginScanProcess::scan (gc::test::pluginScanner(), "VST3", "/nowhere/hang-me.vst3", 300);
    CHECK (outcome.status == PluginScanProcess::Outcome::Status::timedOut);

    outcome = PluginScanProcess::scan (gc::test::pluginScanner(), "VST3", "/nowhere/hang-me.vst3", 60000,
                                       [] { return true; });
    CHECK (outcome.status == PluginScanProcess::Outcome::Status::cancelled);

    outcome = PluginScanProcess::scan (juce::File ("/nowhere/no-such-scanner"), "VST3", bundle);
    CHECK (outcome.status == PluginScanProcess::Outcome::Status::couldNotStart);
}

TEST_CASE ("PluginCatalog: scanning a file finds the plug-in and caches it", "[hosting][catalog]")
{
    gc::test::TempDirectory dir;
    const auto cache = dir / "plugins.xml";
    {
        PluginCatalog catalog (cache, gc::test::pluginScanner());
        CHECK (catalog.effects().empty());
        CHECK (catalog.scanFile ("VST3", gc::test::testPluginBundle().getFullPathName()));
        CHECK (containsName (catalog.effects(), "GC Test Gain"));
    }
    REQUIRE (cache.existsAsFile());

    // A new catalog reads the cache without scanning (the scanner does not even exist).
    PluginCatalog reopened (cache, dir / "no-scanner");
    CHECK (containsName (reopened.effects(), "GC Test Gain"));
}

TEST_CASE ("PluginCatalog: scanning a folder finds the plug-ins in it", "[hosting][catalog]")
{
    gc::test::TempDirectory dir;
    PluginCatalog catalog (dir / "plugins.xml", gc::test::pluginScanner());
    std::vector<float> progress;
    const auto folder = gc::test::testPluginBundle().getParentDirectory();
    const auto count = catalog.scan ("VST3", juce::FileSearchPath (folder.getFullPathName()),
                                     [&] (float p, const juce::String&) { progress.push_back (p); });
    CHECK (count == 1);
    CHECK (containsName (catalog.effects(), "GC Test Gain"));
    CHECK_FALSE (progress.empty());
    CHECK ((dir / "plugins.xml").existsAsFile());
}

TEST_CASE ("PluginCatalog: a crashing plug-in is blacklisted and the app lives on", "[hosting][catalog]")
{
    gc::test::TempDirectory dir;
    const auto cache = dir / "plugins.xml";
    {
        PluginCatalog catalog (cache, gc::test::pluginScanner());
        CHECK_FALSE (catalog.scanFile ("VST3", "/nowhere/crash-me.vst3"));
        CHECK (catalog.blacklist().contains ("/nowhere/crash-me.vst3"));
        CHECK (catalog.effects().empty());
    }
    PluginCatalog reopened (cache, gc::test::pluginScanner());
    CHECK (reopened.blacklist().contains ("/nowhere/crash-me.vst3"));
    reopened.clearBlacklist();
    CHECK (reopened.blacklist().isEmpty());
}

TEST_CASE ("PluginCatalog: references round-trip and create instances", "[hosting][catalog]")
{
    gc::test::TempDirectory dir;
    PluginCatalog catalog (dir / "plugins.xml", gc::test::pluginScanner());
    REQUIRE (catalog.scanFile ("VST3", gc::test::testPluginBundle().getFullPathName()));
    const auto description = catalog.effects().front();

    const auto reference = PluginCatalog::reference (description);
    CHECK (reference.format == "VST3");
    CHECK (reference.identifier == description.createIdentifierString().toStdString());
    const auto found = catalog.find (reference);
    REQUIRE (found.has_value());
    CHECK (found->name == "GC Test Gain");
    CHECK_FALSE (catalog.find (gc::PluginReference { "VST3", "VST3-Nothing-0-0" }).has_value());
    CHECK_FALSE (PluginCatalog::audioUnitTriple (description).has_value());

    juce::String error;
    auto instance = catalog.createInstance (*found, 48000, 256, error);
    REQUIRE (instance != nullptr);
    CHECK (error.isEmpty());
    CHECK (instance->getName() == "GC Test Gain");

    juce::PluginDescription missing = description;
    missing.fileOrIdentifier = (dir / "gone.vst3").getFullPathName();
    CHECK (catalog.createInstance (missing, 48000, 256, error) == nullptr);
    CHECK (error.isNotEmpty());
}

TEST_CASE ("PluginCatalog: the formats of this OS", "[hosting][catalog]")
{
    gc::test::TempDirectory dir;
    PluginCatalog catalog (dir / "plugins.xml", gc::test::pluginScanner());
    const auto formats = catalog.formats();
    CHECK_THAT (formats, Catch::Matchers::VectorContains (std::string ("VST3")));
#if JUCE_MAC
    CHECK_THAT (formats, Catch::Matchers::VectorContains (std::string ("AudioUnit")));
#endif
#if JUCE_LINUX
    CHECK_THAT (formats, Catch::Matchers::VectorContains (std::string ("LV2")));
#endif
}
