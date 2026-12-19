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

RUN_GUI=()
if [[ "$(uname -s)" == "Linux" && -z "${DISPLAY:-}" ]] && command -v xvfb-run >/dev/null; then
  RUN_GUI=(xvfb-run -a)
fi

echo "Running gc_tests…"
${RUN_GUI[@]+"${RUN_GUI[@]}"} "$BUILD_DIR/tests/gc_tests" "$@" \
  --reporter console \
  --reporter "JUnit::out=$BUILD_DIR/gc_tests-junit.xml"

if [[ -f scripts/check-localization-juce.py ]]; then
  echo "Checking Greek localization coverage (JUCE)…"
  python3 scripts/check-localization-juce.py || { echo "Missing Greek strings (above)." >&2; exit 1; }
else
  echo "Localization check: scripts/check-localization-juce.py not present yet; skipped."
fi

if [[ "${SKIP_PYTHON:-0}" != "1" ]]; then
  (cd worker && uv run pytest -q)
fi
