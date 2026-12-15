# Building a distributable app

Guitar Companion ships outside the Mac App Store, signed with a Developer ID
and notarized by Apple. No Xcode is needed: the Command Line Tools include
`codesign`, `notarytool` and `stapler`.

## 1. Self-contained build

```sh
swift scripts/make-icon.swift            # only if you changed the icon (Resources/AppIcon.icns is committed)
EMBED_WORKER=1 scripts/build-app.sh      # ~1 GB, all separation models work
# or, vocals model only (no PyTorch converter, ~350 MB):
EMBED_WORKER=1 WORKER_FLAGS=--without-converter scripts/build-app.sh
```

`EMBED_WORKER=1` runs `scripts/bundle-worker.sh`, which copies uv's
relocatable CPython 3.12 (python-build-standalone) into
`Contents/Resources/worker/python` and installs exactly the locked worker
dependencies with hash checking (`uv export --locked` → `--require-hashes`).
The app prefers this runtime (see `WorkerLocator`) and the Info.plist then
contains no path from the build machine.

Verified: the bundled runtime works after being moved to another path (with
spaces) and with an empty environment; the signed app (hardened runtime)
separates 6 stems with it.

## 2. One-time setup

1. Join the Apple Developer Program and create a **Developer ID Application**
   certificate (developer.apple.com → Certificates). Install it in your login
   keychain and check: `security find-identity -v -p codesigning`.
2. Create an app-specific password for your Apple ID (appleid.apple.com) and
   store the notarization credentials **in the keychain**, never in a file or
   script:

   ```sh
   xcrun notarytool store-credentials gc-notary \
     --apple-id "you@example.com" --team-id TEAMID
   # the password is prompted for and stored in the keychain
   ```

## 3. Sign, notarize, staple

```sh
SIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)" \
NOTARY_PROFILE=gc-notary scripts/sign-and-notarize.sh
```

The script:

1. Signs every Mach-O file of the embedded worker inside-out with the
   hardened runtime and a secure timestamp. The interpreter gets
   `Resources/Worker.entitlements` (empty: no JIT, no unsigned memory,
   library validation on — all binaries carry the same Team ID).
2. Refreshes the wheel `RECORD` hashes of the re-signed binaries
   (`scripts/refresh-record-hashes.py`): `mlx-audio-io` refuses to load a
   native extension whose hash differs from its `RECORD`. Only Mach-O
   entries are updated.
3. Signs the app with `Resources/GuitarCompanion.entitlements`
   (`com.apple.security.device.audio-input`, needed for the guitar input
   under the hardened runtime). The app is not sandboxed: it launches the
   worker as a child process and reads user-chosen files.
4. Zips, submits with `notarytool --wait`, staples the ticket and runs
   `spctl --assess`.

`SIGN_IDENTITY=-` performs the same steps with an ad-hoc signature (no
notarization) to test the hardened runtime locally; it relaxes library
validation for the interpreter because ad-hoc signatures have no Team ID.

## 4. Package

```sh
ditto -c -k --keepParent "build/Guitar Companion.app" "build/Guitar Companion.zip"
# or a disk image:
hdiutil create -volname "Guitar Companion" -srcfolder "build/Guitar Companion.app" \
  -ov -format UDZO "build/Guitar Companion.dmg"
```

Sign and notarize a DMG as well if you distribute one
(`codesign --sign "$SIGN_IDENTITY" --timestamp file.dmg`, then
`notarytool submit` and `stapler staple`).

## Not yet verified

No Developer ID certificate was available while writing this guide, so the
notarization submission itself has not been run. Things to check on the
first real submission:

* `notarytool log <submission-id> --keychain-profile gc-notary` lists any
  binary that was missed or lacks the hardened runtime.
* The PyTorch converter (first use of the 6-stem / Demucs models) under the
  hardened runtime with a Developer ID signature. If it is refused,
  `com.apple.security.cs.allow-unsigned-executable-memory` in
  `Worker.entitlements` is the usual remedy for PyTorch.
* Microphone prompt text (`NSMicrophoneUsageDescription`, English and Greek).

## Licences to ship with the app

MLX (MIT), mlx-audio-separator (MIT), PyTorch (BSD-3), demucs (MIT), CPython
(PSF). Model weights are downloaded on first use, not shipped; check each
model's licence before redistributing weights (the BS-RoFormer SW weight
licence is still to be verified). yt-dlp (Unlicense) is never bundled: users
install it themselves if they want the web import.
