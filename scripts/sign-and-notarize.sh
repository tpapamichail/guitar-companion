#!/usr/bin/env bash
# Signs "Guitar Companion.app" with the hardened runtime and, optionally, notarizes it.
# See docs/DISTRIBUTION.md.
#
#   SIGN_IDENTITY="Developer ID Application: Name (TEAMID)" NOTARY_PROFILE=gc-notary scripts/sign-and-notarize.sh
#   SIGN_IDENTITY=- scripts/sign-and-notarize.sh      # local ad-hoc check of the hardened runtime, no notarization
#
# NOTARY_PROFILE names credentials stored in the keychain with
# `xcrun notarytool store-credentials`; no password is ever passed on the command line.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="${APP:-$ROOT/build/Guitar Companion.app}"
IDENTITY="${SIGN_IDENTITY:?set SIGN_IDENTITY (a Developer ID Application identity, or - for ad hoc)}"
APP_ENT="$ROOT/Resources/GuitarCompanion.entitlements"
WORKER_ENT="$ROOT/Resources/Worker.entitlements"
[[ -d "$APP" ]] || { echo "Build the app first: EMBED_WORKER=1 scripts/build-app.sh" >&2; exit 1; }

TIMESTAMP=(--timestamp)
EXTRA_WORKER_ENT=()
if [[ "$IDENTITY" == "-" ]]; then
  TIMESTAMP=(--timestamp=none)
  # Ad-hoc signatures have no Team ID, so library validation cannot match them;
  # relax it for this local check only. Developer ID builds keep it on.
  EXTRA_WORKER_ENT=(1)
fi

sign() { codesign --force --options runtime "${TIMESTAMP[@]}" --sign "$IDENTITY" "$@"; }

# 1. Inside out: every Mach-O in the embedded worker (extension modules, dylibs, executables).
if [[ -d "$APP/Contents/Resources/worker" ]]; then
  WORKER_ENT_USED="$WORKER_ENT"
  if [[ ${#EXTRA_WORKER_ENT[@]} -gt 0 ]]; then
    WORKER_ENT_USED="$(mktemp -t gc-worker-ent).plist"
    /usr/libexec/PlistBuddy -c "Add :com.apple.security.cs.disable-library-validation bool true" "$WORKER_ENT_USED" >/dev/null
  fi
  count=0
  while IFS= read -r -d '' f; do
    if file -b "$f" | grep -q 'Mach-O'; then
      if file -b "$f" | grep -q 'executable'; then
        sign --entitlements "$WORKER_ENT_USED" "$f"
      else
        sign "$f"
      fi
      count=$((count + 1))
    fi
  done < <(find "$APP/Contents/Resources/worker" -type f \( -name '*.so' -o -name '*.dylib' -o -perm -u+x \) -print0)
  echo "Signed $count worker binaries"
  # Signing changed the binaries; keep the packages' integrity records in step.
  "$APP/Contents/Resources/worker/python/bin/python3" -I -B "$ROOT/scripts/refresh-record-hashes.py" \
    "$APP/Contents/Resources/worker/python/lib/python3.12/site-packages"
fi

# 2. The app itself.
sign --entitlements "$APP_ENT" "$APP"
codesign --verify --deep --strict --verbose=1 "$APP"

# 3. Notarize and staple (Developer ID only).
if [[ "$IDENTITY" != "-" && -n "${NOTARY_PROFILE:-}" ]]; then
  ZIP="$ROOT/build/GuitarCompanion.zip"
  ditto -c -k --keepParent "$APP" "$ZIP"
  xcrun notarytool submit "$ZIP" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$APP"
  spctl --assess --type execute --verbose=2 "$APP"
  rm -f "$ZIP"
fi
echo "Signed: $APP"
