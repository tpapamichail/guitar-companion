#!/usr/bin/env bash
# Builds and tests the JUCE port (app/): configure → build → CTest checks →
# gc_tests (Catch2, JUnit report) → localisation check → worker pytest.
#
# Arguments are passed to gc_tests as Catch2 test specs, e.g.
#   scripts/test-juce.sh "[smoke]"
#   scripts/test-juce.sh "SQLite*"
# Environment:
#   GC_PRESET=debug|release   CMake preset (default: debug)
#   SKIP_PYTHON=1             skip the worker pytest suite
#   SKIP_SWIFT_COMPAT=1       skip the Swift JSON compatibility check (macOS only)
#   GC_WORKER_BACKEND=torch-cpu|torch-cuda
#                             worker extra for pytest (default: torch-cpu,
#                             as in scripts/setup-worker.sh)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
PRESET="${GC_PRESET:-debug}"
BUILD_DIR="$ROOT/build/juce/$PRESET"

echo "Configuring ($PRESET)…"
(cd app && cmake --preset "$PRESET")
echo "Building…"
(cd app && cmake --build --preset "$PRESET")

echo "Running build checks (CTest)…"
ctest --test-dir "$BUILD_DIR" --output-on-failure -E '^gc_tests$'

# Headless Linux: run under Xvfb with a window manager. JUCE windows need the
# WM_PROTOCOLS/_NET_WM_* atoms, which only exist once a WM has interned them.
# The fixed bash -c script receives the test command as positional arguments.
RUN_GUI=()
if [[ "$(uname -s)" == "Linux" && -z "${DISPLAY:-}" ]] && command -v xvfb-run >/dev/null; then
  RUN_GUI=(xvfb-run -a -s "-screen 0 1920x1080x24")
  if command -v openbox >/dev/null; then
    RUN_GUI+=(bash -c 'openbox --sm-disable >/dev/null 2>&1 & sleep 1; "$@"; status=$?; kill %1 2>/dev/null; exit $status' gc-wm)
  fi
fi

JUNIT_REPORT="$BUILD_DIR/gc_tests-junit.xml"
if command -v cygpath >/dev/null; then
  JUNIT_REPORT="$(cygpath -m "$JUNIT_REPORT")" # native path for the Windows binary
fi

# The worker venv must exist before gc_tests: the worker integration test
# ("[integration]") launches the real worker from worker/.venv.
if [[ "${SKIP_PYTHON:-0}" != "1" ]]; then
  WORKER_BACKEND="${GC_WORKER_BACKEND:-torch-cpu}"
  case "$WORKER_BACKEND" in
    torch-cpu|torch-cuda) ;;
    *) echo "GC_WORKER_BACKEND must be torch-cpu or torch-cuda." >&2; exit 2 ;;
  esac
  echo "Syncing the worker environment ($WORKER_BACKEND)…"
  (cd worker && uv sync --locked --extra "$WORKER_BACKEND" --quiet)
fi

echo "Running gc_tests…"
${RUN_GUI[@]+"${RUN_GUI[@]}"} "$BUILD_DIR/tests/gc_tests" "$@" \
  --reporter console \
  --reporter "JUnit::out=$JUNIT_REPORT"

# The real Swift types decode the C++-written documents (and the golden files
# still match the Swift encoder). Needs the Swift toolchain, so macOS only.
if [[ "$(uname -s)" == "Darwin" && "${SKIP_SWIFT_COMPAT:-0}" != "1" ]] && command -v swift >/dev/null; then
  echo "Checking JSON compatibility with the Swift app (swift-compat)…"
  app/tools/swift-compat/run.sh verify
fi

if [[ -f scripts/check-localization-juce.py ]]; then
  echo "Checking Greek localization coverage (JUCE)…"
  python3 scripts/check-localization-juce.py --self-test
  python3 scripts/check-localization-juce.py || { echo "Missing Greek strings (above)." >&2; exit 1; }
else
  echo "Localization check: scripts/check-localization-juce.py not present yet; skipped."
fi

if [[ "${SKIP_PYTHON:-0}" != "1" ]]; then
  echo "Running worker pytest ($WORKER_BACKEND)…"
  (cd worker && uv run --locked --extra "$WORKER_BACKEND" pytest -q)
fi
