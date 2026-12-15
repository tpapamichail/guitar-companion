#!/usr/bin/env bash
# Runs the Swift and Python test suites.
# The explicit plugin path works around Command Line Tools (no Xcode) builds
# intermittently failing to locate the swift-testing macro plugin.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/swiftpm-clt.sh
PLUGINS="$GC_DEVELOPER_DIR/usr/lib/swift/host/plugins/testing"
gc_swiftpm test -Xswiftc -plugin-path -Xswiftc "$PLUGINS" "$@"
echo "Checking Greek localization coverage…"
scripts/check-localization.py el || { echo "Missing Greek strings (above)." >&2; exit 1; }
if [[ "${SKIP_PYTHON:-0}" != "1" ]]; then
  (cd worker && uv run pytest -q)
fi
if [[ -n "${GC_RELEASE_APP:-}" ]]; then
  python3 scripts/test-release.py "$GC_RELEASE_APP"
fi
