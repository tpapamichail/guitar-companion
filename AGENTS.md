# Agent guide

* Communicate with the project owner in Greek; code, identifiers, comments
  and docs in English.
* TDD: no production code without a failing test first. Git flow: work on
  `feature/*` branches, never commit to `develop`/`master` directly, never push
  without asking.
* Run tests with `scripts/test.sh` (not bare `swift test`; see ARCHITECTURE →
  Toolchain notes). Real GPU tests are opt-in (README → Tests).
* Do not use the `@State` macro (Xcode-only plugin); use
  `private let fooState = State(initialValue: …)` with a computed accessor.
* Keep domain logic in `GuitarCompanionCore` (tested); the SwiftUI target only
  wires state to views.
* Only `worker/gc_worker/mlx_backend.py` may import `mlx_audio_separator`.
  Verify library APIs in `worker/.venv` before relying on them.
* Never pass user strings through a shell; launch processes with argv arrays.
* Never delete or modify a user's original audio; library deletes are limited
  to `Songs/<uuid>/`.
* Debug UI walkthrough with snapshots (debug builds only):
  `CONFIG=debug scripts/build-app.sh` then run the binary with
  `-GCDebugRoot <tmp> -GCDebugImport <audio> -GCDebugSnapshotDir <dir>`.
