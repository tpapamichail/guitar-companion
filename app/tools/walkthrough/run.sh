#!/usr/bin/env bash
# Runs the JUCE app's debug automation headless-friendly (debug builds,
# GC_DEBUG_AUTOMATION): the shortcut self-test, then the UI walkthrough with
# lyrics, both on a synthetic song and the stub worker (no GPU, no models).
#
#   app/tools/walkthrough/run.sh <out-dir> [app-executable] [-- extra app arguments]
#
# Environment:
#   GC_WALKTHROUGH_MODE=vocals|band4|band6   separation mode (default vocals)
#   GC_WALKTHROUGH_WORKER=<python>           a real worker interpreter instead of the stub
#   GC_PRESET=debug                          where to find the app when not given
# Writes <out-dir>/snapshots/*.png, walkthrough.log, shortcuts.log and
# shortcuts.txt. Exits non-zero on any FAIL line, a failed shortcut, a missing
# "done" or a missing snapshot. On Linux without a display it runs under
# xvfb-run with openbox (JUCE windows need a window manager).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
OUT="${1:?usage: run.sh <out-dir> [app-executable] [-- app arguments]}"
shift
APP=""
if [[ $# -gt 0 && "$1" != "--" ]]; then
  APP="$1"
  shift
fi
[[ "${1:-}" == "--" ]] && shift
EXTRA=("$@")

if [[ -z "$APP" ]]; then
  ARTEFACTS="$ROOT/build/juce/${GC_PRESET:-debug}/gui/GuitarCompanion_artefacts"
  for candidate in "$ARTEFACTS"/*/"Guitar Companion.app/Contents/MacOS/Guitar Companion" \
                   "$ARTEFACTS"/*/"Guitar Companion" "$ARTEFACTS"/*/"Guitar Companion.exe" \
                   "$ARTEFACTS/Guitar Companion"; do
    if [[ -f "$candidate" ]]; then APP="$candidate"; break; fi
  done
fi
[[ -n "$APP" && -x "$APP" ]] || { echo "App executable not found (build the debug preset first)." >&2; exit 2; }

PYTHON="$(command -v python3 || command -v python)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
rm -rf "$OUT/snapshots" "$OUT/lib-shortcuts" "$OUT/lib-walkthrough"
mkdir -p "$OUT/snapshots"

SONG="$OUT/Funk Practice.wav"
[[ -f "$SONG" ]] || "$PYTHON" "$HERE/fixture.py" "$SONG" 20
export GC_WORKER_PYTHON="${GC_WALKTHROUGH_WORKER:-$HERE/stub_worker.py}"

RUN=()
if [[ "$(uname -s)" == "Linux" && -z "${DISPLAY:-}" ]] && command -v xvfb-run >/dev/null; then
  RUN=(xvfb-run -a -s "-screen 0 1920x1080x24")
  if command -v openbox >/dev/null; then
    RUN+=(bash -c 'openbox --sm-disable >/dev/null 2>&1 & sleep 1; "$@"; status=$?; kill %1 2>/dev/null; exit $status' gc-wm)
  fi
fi

status=0

echo "Shortcut self-test…"
${RUN[@]+"${RUN[@]}"} "$APP" --gc-debug-root "$OUT/lib-shortcuts" --gc-debug-shortcut-test "$SONG" \
  ${EXTRA[@]+"${EXTRA[@]}"} 2>&1 | tee "$OUT/shortcuts.log" || status=1
if [[ ! -f "$OUT/lib-shortcuts/shortcuts.txt" ]]; then
  echo "FAIL: no shortcuts.txt written" >&2
  status=1
elif [[ -s "$OUT/lib-shortcuts/shortcuts.txt" ]]; then
  echo "FAIL: shortcut self-test:" >&2
  cat "$OUT/lib-shortcuts/shortcuts.txt" >&2
  status=1
fi
[[ -f "$OUT/lib-shortcuts/shortcuts.txt" ]] && cp "$OUT/lib-shortcuts/shortcuts.txt" "$OUT/shortcuts.txt"

echo "Walkthrough (${GC_WALKTHROUGH_MODE:-vocals})…"
${RUN[@]+"${RUN[@]}"} "$APP" --gc-debug-root "$OUT/lib-walkthrough" --gc-debug-import "$SONG" \
  --gc-debug-snapshot-dir "$OUT/snapshots" --gc-debug-mode "${GC_WALKTHROUGH_MODE:-vocals}" \
  --gc-debug-lyrics "$HERE/song.lrc" ${EXTRA[@]+"${EXTRA[@]}"} 2>&1 | tee "$OUT/walkthrough.log" || status=1

if grep -q '^\[automation\] FAIL' "$OUT/walkthrough.log"; then
  echo "FAIL lines in the walkthrough (above)." >&2
  status=1
fi
grep -q '^\[automation\] done' "$OUT/walkthrough.log" || { echo "FAIL: the walkthrough did not finish." >&2; status=1; }

expected=(0-empty 1-imported 1b-edit-info 1c-renamed 1d-setup 2-separating 3-loaded lyrics lyrics-editor songbook
          songbook-focus 3b-mixer 3c-focus 3d-loop 5-studio 6-statistics 7-settings)
[[ "${GC_WALKTHROUGH_MODE:-vocals}" == "vocals" ]] && expected+=(3b-vocal-leveling)
for name in "${expected[@]}"; do
  for theme in light dark; do
    [[ -s "$OUT/snapshots/$name-$theme.png" ]] || { echo "FAIL: missing snapshot $name-$theme.png" >&2; status=1; }
  done
done
for name in 3-mixer-dark 4-mixer-light; do
  [[ -s "$OUT/snapshots/$name.png" ]] || { echo "FAIL: missing snapshot $name.png" >&2; status=1; }
done

exit $status
