// A fake packaged worker runtime for the "Install GPU support" tests.
#pragma once

#include "AppControllerTestSupport.h"
#include "gc/worker/WorkerLocator.h"

namespace gc::test
{
/** A packaged runtime: the embedded interpreter, uv and the requirement files. */
struct PackagedRuntime
{
    TempDir dir;
    AppPaths::Platform platform;

    explicit PackagedRuntime (AppPaths::Platform p, bool withUv = true, bool withRequirements = true) : platform (p)
    {
        const auto windows = platform == AppPaths::Platform::windows;
        executable (windows ? "worker/python/python.exe" : "worker/python/bin/python3");
        if (withUv)
            executable (windows ? "worker/uv.exe" : "worker/uv");
        if (withRequirements)
            for (auto* name : { "worker/torch-cuda.txt", "worker/torch-cpu.txt" })
                REQUIRE (dir.file().getChildFile (name).replaceWithText ("torch==2.16.0 --hash=sha256:00\n"));
    }

    void executable (const char* relative)
    {
        const auto file = dir.file().getChildFile (relative);
        REQUIRE (file.getParentDirectory().createDirectory());
        REQUIRE (file.replaceWithText ("#!/bin/sh\n"));
#if ! JUCE_WINDOWS
        // Windows has no execute bit (JUCE returns false there); an existing
        // .exe is what ToolLocator::isExecutableFile accepts on that platform.
        REQUIRE (file.setExecutePermission (true));
#endif
    }

    worker::WorkerLocator::Context context() const
    {
        worker::WorkerLocator::Context c;
        c.platform = platform;
        c.environment = [] (const char*) { return std::optional<std::string> {}; };
        c.runtimeBase = dir.file();
        return c;
    }

    std::string path (const char* relative) const { return dir.file().getChildFile (relative).getFullPathName().toStdString(); }
};
} // namespace gc::test
