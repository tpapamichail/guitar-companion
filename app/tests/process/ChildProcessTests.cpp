// New in the port (plan WP3): the argv-only child process wrapper.
#include <catch2/catch_test_macros.hpp>

#include "TestPython.h"
#include "gc/process/ChildProcess.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <thread>

using namespace gc::process;

namespace
{
juce::File requirePython()
{
    const auto python = gc::test::python();
    if (! python)
        SKIP ("No Python 3 interpreter found (set GC_TEST_PYTHON)");
    return *python;
}

ProcessSpec pythonCode (const juce::File& python, const std::string& code, std::vector<std::string> arguments = {})
{
    ProcessSpec spec;
    spec.executable = python;
    spec.arguments = { "-c", code };
    spec.arguments.insert (spec.arguments.end(), arguments.begin(), arguments.end());
    return spec;
}

struct TempDir
{
    juce::File dir = juce::File::createTempFile ("gc-process");
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};
} // namespace

TEST_CASE ("ChildProcess: arguments reach the child verbatim, without a shell", "[process]")
{
    const auto python = requirePython();
    const std::vector<std::string> arguments { "a b", "\"double\" 'single'", ";&|$(echo x)`id` > out < in *", "back\\slash\\",
                                               "", "trailing\\\\", "Κύμα ü 日本", "%PATH% !x! ^&" };
    const auto result = run (pythonCode (python, "import json, sys; sys.stdout.write(json.dumps(sys.argv[1:]))", arguments));
    CHECK (result.exitStatus == 0);
    CHECK (nlohmann::json::parse (result.output).get<std::vector<std::string>>() == arguments);
}

TEST_CASE ("ChildProcess: the environment is exactly the given one", "[process]")
{
    gc::test::setEnvironmentVariable ("GC_TEST_SECRET_TOKEN", "s");
    std::map<std::string, std::string> environment { { "GC_A", "1" }, { "GC_B", "Κύμα; $HOME" } };
#if JUCE_WINDOWS
    // No env(1) here: ask Python (a plain executable on Windows), which needs SYSTEMROOT.
    const auto python = requirePython();
    environment["SYSTEMROOT"] = gc::test::minimalPythonEnvironment()["SYSTEMROOT"];
    auto spec = pythonCode (python, "import json, os; print(json.dumps(dict(os.environ)))");
#else
    // env(1) prints exactly what it got. (macOS /usr/bin/python3 is an xcrun
    // shim that adds SDKROOT and friends to its own environment.)
    ProcessSpec spec;
    spec.executable = juce::File ("/usr/bin/env");
#endif
    spec.environment = environment;
    const auto result = run (spec);
    gc::test::setEnvironmentVariable ("GC_TEST_SECRET_TOKEN", nullptr);
    REQUIRE (result.exitStatus == 0);
#if JUCE_WINDOWS
    // Windows environment names are case-insensitive; Python upper-cases them.
    std::map<std::string, std::string> expected;
    for (const auto& [name, value] : environment)
        expected[juce::String (name).toUpperCase().toStdString()] = value;
    CHECK (nlohmann::json::parse (result.output).get<std::map<std::string, std::string>>() == expected);
#else
    std::map<std::string, std::string> seen;
    juce::StringArray lines;
    lines.addLines (juce::String (juce::CharPointer_UTF8 (result.output.c_str())));
    for (const auto& line : lines)
        if (line.isNotEmpty())
            seen[line.upToFirstOccurrenceOf ("=", false, false).toStdString()] = line.fromFirstOccurrenceOf ("=", false, false).toStdString();
    CHECK (seen == environment);
#endif
}

TEST_CASE ("ChildProcess: without an explicit environment the parent's is inherited", "[process]")
{
    const auto python = requirePython();
    gc::test::setEnvironmentVariable ("GC_TEST_INHERITED", "yes");
    const auto result = run (pythonCode (python, "import os; print(os.environ.get('GC_TEST_INHERITED', 'missing'), end='')"));
    gc::test::setEnvironmentVariable ("GC_TEST_INHERITED", nullptr);
    CHECK (result.output == "yes");
}

TEST_CASE ("ChildProcess: writes stdin, closes it and reads stdout to end-of-file", "[process]")
{
    const auto python = requirePython();
    auto spec = pythonCode (python, "import sys\nfor line in sys.stdin:\n    sys.stdout.write(line.upper()); sys.stdout.flush()");
#if JUCE_WINDOWS
    // Windows Python decodes a stdin pipe with the ANSI code page unless in
    // UTF-8 mode, so it could not upper-case the Greek line; the real worker
    // gets the same flag from WorkerLocator.
    spec.arguments.insert (spec.arguments.begin(), { "-X", "utf8" });
#endif
    ChildProcess child (spec);
    CHECK (child.write ("hello\n"));
    CHECK (child.write ("κύμα\n"));
    child.closeInput();
    std::string output;
    for (auto chunk = child.readOutput(); ! chunk.empty(); chunk = child.readOutput())
        output += chunk;
    juce::String text (juce::CharPointer_UTF8 (output.c_str()));
    CHECK (text.removeCharacters ("\r") == juce::String (juce::CharPointer_UTF8 ("HELLO\nΚΎΜΑ\n")));
    CHECK (child.waitForExit (10000) == 0);
}

TEST_CASE ("ChildProcess: reports the exit status", "[process]")
{
    const auto python = requirePython();
    CHECK (run (pythonCode (python, "import sys; sys.exit(7)")).exitStatus == 7);
    CHECK (run (pythonCode (python, "pass")).exitStatus == 0);
}

TEST_CASE ("ChildProcess: stderr is appended to the log file", "[process]")
{
    const auto python = requirePython();
    TempDir temp;
    const auto log = temp.dir.getChildFile ("Logs/worker.log");
    REQUIRE (log.getParentDirectory().createDirectory());
    REQUIRE (log.replaceWithText ("old\n"));
    auto spec = pythonCode (python, "import sys; sys.stderr.write('new\\n'); print('out')");
    spec.standardError = ProcessSpec::Errors::appendToFile;
    spec.errorLog = log;
    for (int i = 0; i < 2; ++i)
    {
        const auto result = run (spec);
        CHECK (result.exitStatus == 0);
        CHECK (result.errors.empty());
        CHECK (juce::String (result.output).trim() == "out");
    }
    CHECK (log.loadFileAsString().removeCharacters ("\r") == "old\nnew\nnew\n");
}

TEST_CASE ("ChildProcess: an error log is created when missing", "[process]")
{
    const auto python = requirePython();
    TempDir temp;
    const auto log = temp.dir.getChildFile ("worker.log");
    auto spec = pythonCode (python, "import sys; sys.stderr.write('x')");
    spec.standardError = ProcessSpec::Errors::appendToFile;
    spec.errorLog = log;
    CHECK (run (spec).exitStatus == 0);
    CHECK (log.loadFileAsString() == "x");
}

TEST_CASE ("ChildProcess: collects large stdout and stderr together without blocking", "[process]")
{
    const auto python = requirePython();
    auto spec = pythonCode (python, "import sys\nfor i in range(2000):\n    sys.stdout.write('o' * 500 + '\\n'); sys.stderr.write('e' * 500 + '\\n')");
    spec.standardError = ProcessSpec::Errors::pipe;
    const auto result = run (spec);
    CHECK (result.exitStatus == 0);
    CHECK (juce::String (result.output).removeCharacters ("\r\n").length() == 2000 * 500);
    CHECK (juce::String (result.errors).removeCharacters ("\r\n").length() == 2000 * 500);
}

TEST_CASE ("ChildProcess: run feeds its input", "[process]")
{
    const auto python = requirePython();
    const auto result = run (pythonCode (python, "import sys; sys.stdout.write(sys.stdin.read()[::-1])"), "abc");
    CHECK (result.output == "cba");
}

TEST_CASE ("ChildProcess: non-ASCII paths in arguments and the working directory", "[process]")
{
    const auto python = requirePython();
    TempDir temp;
    const auto folder = temp.dir.getChildFile (juce::CharPointer_UTF8 ("Κύμα ü 日本"));
    REQUIRE (folder.createDirectory());
    const auto script = folder.getChildFile (juce::CharPointer_UTF8 ("σενάριο.py"));
    REQUIRE (script.replaceWithText ("import os, sys\nwith open(sys.argv[1], encoding='utf-8') as f:\n    data = f.read()\n"
                                     "sys.stdout.buffer.write((data + '|' + os.path.basename(os.getcwd())).encode('utf-8'))\n"));
    const auto data = folder.getChildFile (juce::CharPointer_UTF8 ("δεδομένα.txt"));
    REQUIRE (data.replaceWithText ("ok"));
    ProcessSpec spec;
    spec.executable = python;
    spec.arguments = { script.getFullPathName().toStdString(), data.getFullPathName().toStdString() };
    spec.workingDirectory = folder;
    const auto result = run (spec);
    CHECK (result.exitStatus == 0);
    CHECK (juce::String (juce::CharPointer_UTF8 (result.output.c_str())) == juce::String (juce::CharPointer_UTF8 ("ok|Κύμα ü 日本")));
}

TEST_CASE ("ChildProcess: a missing executable cannot be started", "[process]")
{
    ProcessSpec spec;
    spec.executable = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc-nonexistent/python");
    CHECK_THROWS_AS (ChildProcess (spec), ProcessError);
    CHECK_THROWS_AS (run (spec), ProcessError);
}

TEST_CASE ("ChildProcess: kill stops a running child and waiting can time out", "[process]")
{
    const auto python = requirePython();
    auto spec = pythonCode (python, "import time; time.sleep(60)");
    spec.standardInput = ProcessSpec::Input::none;
    ChildProcess child (spec);
    CHECK (child.processID() > 0);
    CHECK (child.waitForExit (50) == std::nullopt);
    child.kill();
    const auto status = child.waitForExit (10000);
    REQUIRE (status.has_value());
    CHECK (*status != 0);
    CHECK_FALSE (child.write ("late\n"));
}

TEST_CASE ("ChildProcess: run stops the child when cancelled", "[process]")
{
    const auto python = requirePython();
    CancelToken token;
    std::thread canceller ([token]
                           {
                               std::this_thread::sleep_for (std::chrono::milliseconds (200));
                               token.cancel();
                           });
    const auto start = std::chrono::steady_clock::now();
    const auto result = run (pythonCode (python, "import time; time.sleep(60)"), {}, &token);
    canceller.join();
    CHECK (result.cancelled);
    CHECK (std::chrono::steady_clock::now() - start < std::chrono::seconds (10));
}

TEST_CASE ("ChildProcess: destroying a running child stops it", "[process]")
{
    const auto python = requirePython();
    const auto start = std::chrono::steady_clock::now();
    {
        ChildProcess child (pythonCode (python, "import time; time.sleep(60)"));
    }
    CHECK (std::chrono::steady_clock::now() - start < std::chrono::seconds (10));
}

TEST_CASE ("CancelToken: handlers run once, immediately when already cancelled", "[process]")
{
    CancelToken token;
    int calls = 0;
    token.onCancel ([&] { ++calls; });
    CHECK_FALSE (token.isCancelled());
    const auto copy = token;
    copy.cancel();
    token.cancel();
    CHECK (token.isCancelled());
    CHECK (calls == 1);
    token.onCancel ([&] { ++calls; });
    CHECK (calls == 2);
}
