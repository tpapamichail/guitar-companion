#!/usr/bin/env bash
# Builds the standalone, unsigned JUCE app package for this OS with the
# embedded Python worker (scripts/bundle-worker.py; plan WP20):
#
#   macOS arm64   build/juce/package/Guitar Companion.app (ad-hoc signed)
#                 + GuitarCompanion-<version>-macos-arm64.dmg
#   Windows x64   GuitarCompanion-<version>-windows-x64-setup.exe (Inno Setup 6)
#   Linux x64     GuitarCompanion-<version>-linux-x86_64.AppImage
#
#   scripts/build-juce-app.sh
#   EMBED_WORKER=0 scripts/build-juce-app.sh       # no worker (quick package check)
#   DEBUG_AUTOMATION=1 scripts/build-juce-app.sh   # release build with the -GCDebug* walkthrough
#   GC_PACKAGE_DIR=<dir> scripts/build-juce-app.sh  # output folder (default build/juce/package)
#
# Runs in bash on all three OSes (Git Bash on Windows, inside an MSVC
# developer environment with Ninja). Needs uv; Linux also downloads the pinned
# linuxdeploy and appimagetool (checked by SHA-256) into build/juce/_tools.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
EMBED_WORKER="${EMBED_WORKER:-1}"
DEBUG_AUTOMATION="${DEBUG_AUTOMATION:-0}"
BUILD_DIR="$ROOT/build/juce/package-build$([[ "$DEBUG_AUTOMATION" == 1 ]] && echo -automation || true)"
OUT="${GC_PACKAGE_DIR:-$ROOT/build/juce/package}"
TOOLS="$ROOT/build/juce/_tools"
VERSION="$(sed -n 's/^project(GuitarCompanion VERSION \([0-9.]*\).*/\1/p' app/CMakeLists.txt)"
[[ -n "$VERSION" ]] || { echo "No project version in app/CMakeLists.txt" >&2; exit 1; }
PRODUCT="Guitar Companion"

case "$(uname -s)" in
  Darwin) OS=macos ;;
  Linux) OS=linux ;;
  MINGW*|MSYS*|CYGWIN*) OS=windows ;;
  *) echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac
command -v uv >/dev/null || { echo "uv is required: https://docs.astral.sh/uv/" >&2; exit 1; }
# Any Python 3.12 runs the packaging scripts (uv provides one if needed).
py() { uv run --no-project --python 3.12 python "$@"; }
native() { if [[ "$OS" == windows ]]; then cygpath -w "$1"; else printf '%s' "$1"; fi; }

echo "Configuring the release build…"
# A fresh configuration: the flags below only apply to a new cache.
rm -rf "$BUILD_DIR/CMakeCache.txt" "$BUILD_DIR/CMakeFiles"
CONFIGURE=(-S app -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGC_BUILD_TESTS=OFF
  "-DGC_DEBUG_AUTOMATION=$([[ "$DEBUG_AUTOMATION" == 1 ]] && echo ON || echo OFF)"
  "-DGC_DOWNLOAD_CACHE=$ROOT/build/juce/_downloads")
# Source paths of this checkout (assert messages use __FILE__) stay out of the binary.
if [[ "$OS" == windows ]]; then
  # One self-contained executable: no Visual C++ redistributable needed.
  CONFIGURE+=(-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
    "-DCMAKE_C_FLAGS_INIT=/d1trimfile:$(native "$ROOT")" "-DCMAKE_CXX_FLAGS_INIT=/d1trimfile:$(native "$ROOT")")
else
  CONFIGURE+=("-DCMAKE_C_FLAGS_INIT=-ffile-prefix-map=$ROOT/=" "-DCMAKE_CXX_FLAGS_INIT=-ffile-prefix-map=$ROOT/=")
fi
[[ "$OS" == macos ]] && CONFIGURE+=(-DCMAKE_OSX_ARCHITECTURES=arm64)
cmake "${CONFIGURE[@]}"
echo "Building…"
cmake --build "$BUILD_DIR" --target GuitarCompanion
ARTEFACTS="$BUILD_DIR/gui/GuitarCompanion_artefacts/Release"

rm -rf "$OUT"
mkdir -p "$OUT"
bundle_worker() {
  if [[ "$EMBED_WORKER" == "1" ]]; then
    py scripts/bundle-worker.py "$(native "$1")"
  fi
}

package_macos() {
  local app="$OUT/$PRODUCT.app"
  ditto "$ARTEFACTS/$PRODUCT.app" "$app"
  # Release objects carry no debug map, but strip local symbols anyway.
  strip -S "$app/Contents/MacOS/$PRODUCT"
  cp Resources/AppIcon.icns "$app/Contents/Resources/AppIcon.icns"
  plutil -replace CFBundleIconFile -string AppIcon "$app/Contents/Info.plist"
  cp app/LICENSE "$app/Contents/Resources/LICENSE.txt"
  bundle_worker "$app/Contents/Resources/worker"
  # Ad-hoc signature (no Developer ID): Apple Silicon needs a valid signature to
  # launch. Only the app is signed; the wheels keep their own linker signatures,
  # so their RECORD hashes stay valid (refreshed in case anything was re-signed,
  # decision 26).
  codesign --force --sign - --timestamp=none "$app"
  if [[ -d "$app/Contents/Resources/worker/python" ]]; then
    "$app/Contents/Resources/worker/python/bin/python3" -I -B scripts/refresh-record-hashes.py \
      "$app/Contents/Resources/worker/python/lib/python3.12/site-packages"
  fi
  codesign --verify --deep --strict "$app"

  local stage="$OUT/dmg"
  mkdir -p "$stage"
  ditto "$app" "$stage/$PRODUCT.app"
  ln -s /Applications "$stage/Applications"
  hdiutil create -volname "$PRODUCT" -srcfolder "$stage" -fs HFS+ -format ULMO -ov \
    "$OUT/GuitarCompanion-$VERSION-macos-arm64.dmg"
  rm -rf "$stage"
}

package_windows() {
  local stage="$OUT/windows/$PRODUCT"
  mkdir -p "$stage"
  cp "$ARTEFACTS/$PRODUCT.exe" "$stage/"
  cp app/LICENSE "$stage/LICENSE.txt"
  bundle_worker "$stage/worker"

  local iscc
  iscc="$(command -v iscc || command -v ISCC || true)"
  for candidate in "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" "/c/Program Files/Inno Setup 6/ISCC.exe"; do
    [[ -z "$iscc" && -x "$candidate" ]] && iscc="$candidate"
  done
  [[ -n "$iscc" ]] || { echo "Inno Setup 6 (ISCC.exe) is required: choco install innosetup" >&2; exit 1; }
  # The Greek wizard texts are a pinned upstream file (see GuitarCompanion.iss).
  local iss="$ROOT/app/packaging/windows/GuitarCompanion.iss"
  local pinned actual
  pinned="$(sed -n 's/^; Greek\.isl SHA-256: \([0-9a-f]\{64\}\).*/\1/p' "$iss")"
  actual="$(sha256sum "$ROOT/app/packaging/windows/Greek.isl" | cut -d' ' -f1)"
  [[ -n "$pinned" && "$pinned" == "$actual" ]] || { echo "Greek.isl does not match its pinned SHA-256" >&2; exit 1; }
  # No MSYS path conversion for the /D switches. The full compiler log names
  # every file (thousands for the worker), so keep it aside and show the
  # language files it read.
  local log="$OUT/iscc.log"
  if ! MSYS2_ARG_CONV_EXCL='*' "$iscc" "/DAppVersion=$VERSION" "/DSourceDir=$(native "$stage")" \
    "/DOutputDir=$(native "$OUT")" "/DOutputName=GuitarCompanion-$VERSION-windows-x64-setup" \
    "$(native "$iss")" > "$log" 2>&1; then
    tail -n 60 "$log" >&2
    exit 1
  fi
  echo "Installer languages (Inno Setup log):"
  grep -E "Inno Setup [0-9]|Parsing \[Languages\]|Parsing \[LangOptions\]|Reading (default messages|file: .*\.isl)|Successful compile" "$log" || true
  rm -f "$log"
}

# Pinned AppImage tools (release tag + SHA-256 of the x86_64 AppImage).
LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_SHA256="${LINUXDEPLOY_SHA256:-c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d}"
APPIMAGETOOL_URL="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
APPIMAGETOOL_SHA256="${APPIMAGETOOL_SHA256:-ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0}"

fetch_tool() { # url sha256 destination
  if [[ ! -x "$3" ]]; then
    mkdir -p "$(dirname "$3")"
    curl -fsSL --retry 3 -o "$3.download" "$1"
    echo "$2  $3.download" | sha256sum -c - >/dev/null || { echo "Checksum mismatch: $1" >&2; exit 1; }
    chmod +x "$3.download"
    mv "$3.download" "$3"
  fi
}

package_linux() {
  local appdir="$OUT/AppDir"
  fetch_tool "$LINUXDEPLOY_URL" "$LINUXDEPLOY_SHA256" "$TOOLS/linuxdeploy-x86_64.AppImage"
  fetch_tool "$APPIMAGETOOL_URL" "$APPIMAGETOOL_SHA256" "$TOOLS/appimagetool-x86_64.AppImage"
  # The tools are AppImages themselves; CI runners have no FUSE.
  export APPIMAGE_EXTRACT_AND_RUN=1

  mkdir -p "$appdir/usr/bin" "$appdir/usr/lib/guitar-companion"
  install -m 755 "$ARTEFACTS/$PRODUCT" "$appdir/usr/bin/guitar-companion"
  strip --strip-unneeded "$appdir/usr/bin/guitar-companion"
  cp app/LICENSE "$appdir/usr/lib/guitar-companion/LICENSE.txt"
  # The app's shared libraries (system base libraries stay on the excludelist),
  # AppRun, the desktop entry and the icon.
  "$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$appdir" \
    --executable "$appdir/usr/bin/guitar-companion" \
    --desktop-file app/packaging/linux/guitar-companion.desktop \
    --icon-file app/packaging/linux/guitar-companion.png
  # After linuxdeploy, so it leaves the relocatable runtime alone.
  bundle_worker "$appdir/usr/lib/guitar-companion/worker"
  ARCH=x86_64 "$TOOLS/appimagetool-x86_64.AppImage" --no-appstream "$appdir" \
    "$OUT/GuitarCompanion-$VERSION-linux-x86_64.AppImage"
}

"package_$OS"
echo "Packages in $OUT:"
find "$OUT" -maxdepth 1 -type f \( -name '*.dmg' -o -name '*.exe' -o -name '*.AppImage' \) -exec ls -l {} \;
