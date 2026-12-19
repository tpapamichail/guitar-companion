#!/usr/bin/env bash
# Builds and runs swift-compat with a scratch path outside the source tree.
#   app/tools/swift-compat/run.sh generate   rewrite app/tests/fixtures/golden from Swift
#   app/tools/swift-compat/run.sh verify     check golden files and decode the C++-written ones
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
SCRATCH="${SWIFT_COMPAT_SCRATCH:-$ROOT/build/swift-compat}"
COMMAND="${1:-verify}"
swift build --package-path "$HERE" --scratch-path "$SCRATCH" -c debug >&2
exec "$SCRATCH/debug/swift-compat" "$COMMAND" "$ROOT/app/tests/fixtures/golden"
