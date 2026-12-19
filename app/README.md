# Guitar Companion — JUCE port

Cross-platform (macOS arm64, Windows x64, Linux x64) JUCE 8 C++20 port of
Guitar Companion. The plan, work packages and persistence contract are in
[`docs/JUCE_PORT_PLAN.md`](../docs/JUCE_PORT_PLAN.md); the architecture in
[`ARCHITECTURE.md`](ARCHITECTURE.md). Packages: `scripts/build-juce-app.sh`
(see the repository README).

Everything under `app/` is licensed **AGPL-3.0** ([`LICENSE`](LICENSE)), as
required by JUCE's AGPL licence. The rest of the repository stays MIT.

## Building

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler (Apple clang from the
Command Line Tools is enough on macOS — no Xcode), and network access for the
first configure. On Linux install the JUCE packages listed in
[`.github/workflows/juce.yml`](../.github/workflows/juce.yml) (ALSA, JACK,
curl, freetype, fontconfig, X11 headers; `xvfb` for headless tests). On Windows
run from a Developer shell (MSVC) with `CC=cl CXX=cl`.

```sh
scripts/test-juce.sh                 # configure + build + all checks and tests
scripts/test-juce.sh "[smoke]"       # arguments are Catch2 test specs
GC_PRESET=release scripts/test-juce.sh
SKIP_PYTHON=1 scripts/test-juce.sh   # skip the worker pytest suite
```

By hand (presets live in `app/`; build trees go to `build/juce/<preset>/`):

```sh
cd app
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The app bundle/executable is written to
`build/juce/<preset>/gui/GuitarCompanion_artefacts/<Config>/` (`Guitar Companion.app`
on macOS).

### Dependencies

[`cmake/Dependencies.cmake`](cmake/Dependencies.cmake) pins every third-party
library by commit archive and hash. Archives are downloaded once into
`build/juce/_downloads/` (shared by all presets and cached in CI) and verified
on every configure. Offline configures work once that directory is populated.
`ccache` is used automatically when installed.

### Targets

| Target | Kind | Notes |
|---|---|---|
| `gc_juce` | static | the only target linking JUCE modules; re-exports their defines |
| `gc_core` | static | domain logic; must not include GUI or hosting modules (CTest `CheckCoreIncludes`) |
| `gc_hosting` | static | audio device and plug-in hosting |
| `gc_ui` | static | components, windows, commands |
| `GuitarCompanion` | app | `gui/src/Main.cpp` only |
| `gc_tests` | Catch2 | one binary for all tests; a listener keeps one `ScopedJuceInitialiser_GUI` alive for the run |
| `gc_test_plugin` | VST3 | gain plug-in used by the hosting tests |

### Adding code and tests

`app/CMakeLists.txt` and `cmake/Dependencies.cmake` are frozen after WP0.

* Core sources: create `core/src/<area>/CMakeLists.txt` with
  `target_sources(gc_core PRIVATE Foo.cpp)`; public headers go in
  `core/include/gc/<area>/Foo.h` (include as `"gc/<area>/Foo.h"`). Areas:
  `support domain persist library import process worker audio analysis export studio app`.
* Tests: create `tests/<area>/CMakeLists.txt` with
  `target_sources(gc_tests PRIVATE FooTests.cpp)` (one file per ported Swift
  test file, same base name; no globbing). Fixtures live in `tests/fixtures/`
  (`GC_TEST_FIXTURES_DIR`).
* Third-party headers available to `gc_core` users: `<nlohmann/json.hpp>`,
  `<pffft/pffft.h>`, `<signalsmith-stretch/signalsmith-stretch.h>`; privately
  linked: `<sqlite3.h>`, `<taglib/*.h>`, `<reproc++/*.hpp>`, `<utf8proc.h>`.
