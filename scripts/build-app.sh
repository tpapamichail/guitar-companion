#!/usr/bin/env bash
# Builds "Guitar Companion.app" (arm64) from the Swift package.
# No Xcode required: uses SwiftPM from the Command Line Tools and ad-hoc signing.
#
#   scripts/build-app.sh                  # release build into build/, uses worker/.venv
#   CONFIG=debug scripts/build-app.sh
#   EMBED_WORKER=1 scripts/build-app.sh   # self-contained: embeds the Python runtime (~1 GB)
#   EMBED_WORKER=1 WORKER_FLAGS=--without-converter scripts/build-app.sh   # vocals model only (~350 MB)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
CONFIG="${CONFIG:-release}"
EMBED_WORKER="${EMBED_WORKER:-0}"
APP="$ROOT/build/Guitar Companion.app"
PYTHON="$ROOT/worker/.venv/bin/python"

if [[ "$EMBED_WORKER" != "1" && ! -x "$PYTHON" ]]; then
  echo "Worker environment missing; running scripts/setup-worker.sh" >&2
  "$ROOT/scripts/setup-worker.sh"
fi

source scripts/swiftpm-clt.sh
gc_swiftpm build -c "$CONFIG" --arch arm64 --product GuitarCompanion
BIN="$(gc_swiftpm build -c "$CONFIG" --arch arm64 --show-bin-path)"

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
EXECUTABLE="$APP/Contents/MacOS/GuitarCompanion"
cp "$BIN/GuitarCompanion" "$EXECUTABLE"
# Swift Build also adds the local toolchain as a second Swift runtime path.
# Remove it from the packaged binary before signing, keeping the system paths.
if [[ -n "$GC_CLT_ROOT" ]]; then
  while IFS= read -r path; do
    if [[ "$path" == "$GC_CLT_ROOT/"* ]]; then
      codesign --remove-signature "$EXECUTABLE"
      install_name_tool -delete_rpath "$path" "$EXECUTABLE"
    fi
  done < <(otool -l "$EXECUTABLE" | sed -n 's/^ *path \(.*\) (offset [0-9]*)$/\1/p')
fi
cp -R "$BIN/GuitarCompanion_GuitarCompanion.bundle" "$APP/Contents/Resources/"
[[ -f "$ROOT/Resources/AppIcon.icns" ]] && cp "$ROOT/Resources/AppIcon.icns" "$APP/Contents/Resources/"

# Development builds point at worker/.venv; self-contained builds carry their own runtime
# and must not record a path from the build machine.
WORKER_KEY="  <key>GCWorkerPython</key><string>$PYTHON</string>"
if [[ "$EMBED_WORKER" == "1" ]]; then
  # SwiftPM leaves absolute paths to object files in the release debug map.
  if [[ "$CONFIG" == "release" ]]; then strip -S "$APP/Contents/MacOS/GuitarCompanion"; fi
  "$ROOT/scripts/bundle-worker.sh" "$APP/Contents/Resources/worker" ${WORKER_FLAGS:-}
  WORKER_KEY=""
fi

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleIdentifier</key><string>app.guitarcompanion.GuitarCompanion</string>
  <key>CFBundleName</key><string>Guitar Companion</string>
  <key>CFBundleDisplayName</key><string>Guitar Companion</string>
  <key>CFBundleExecutable</key><string>GuitarCompanion</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>CFBundleLocalizations</key><array><string>en</string><string>el</string></array>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.music</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSSupportsAutomaticTermination</key><false/>
  <key>NSMicrophoneUsageDescription</key><string>Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. Audio stays on this Mac.</string>
$WORKER_KEY
</dict>
</plist>
PLIST
mkdir -p "$APP/Contents/Resources/el.lproj" "$APP/Contents/Resources/en.lproj"
cat > "$APP/Contents/Resources/el.lproj/InfoPlist.strings" <<'STRINGS'
"NSMicrophoneUsageDescription" = "Το Guitar Companion ακούει την είσοδο της κιθάρας σας για το κουρδιστήρι, το monitoring και την εγγραφή. Ο ήχος μένει σε αυτό το Mac.";
STRINGS
cat > "$APP/Contents/Resources/en.lproj/InfoPlist.strings" <<'STRINGS'
"NSMicrophoneUsageDescription" = "Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. Audio stays on this Mac.";
STRINGS
plutil -lint "$APP/Contents/Info.plist" >/dev/null
codesign --force --sign - --timestamp=none "$APP"
echo "Built: $APP"
echo "Launch: open \"$APP\""
