#!/usr/bin/env bash
# Builds a self-contained, relocatable worker runtime:
#   <destination>/python/bin/python3   CPython 3.12 (python-build-standalone, as installed by uv)
#   ...site-packages                    locked dependencies (hash-checked) + gc_worker
#
# Used by `EMBED_WORKER=1 scripts/build-app.sh`, which places it in
# "Guitar Companion.app/Contents/Resources/worker". The app prefers this runtime
# over a development virtualenv (see WorkerLocator).
#
#   scripts/bundle-worker.sh <destination> [--without-converter]
#
# Without the converter (PyTorch + demucs, ~600 MB) only the vocals model works
# out of the box; 6-stem and 4-stem models need a one-time conversion.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${1:?usage: bundle-worker.sh <destination> [--without-converter]}"
EXTRAS=(--extra convert)
[[ "${2:-}" == "--without-converter" ]] && EXTRAS=()

command -v uv >/dev/null || { echo "uv is required: brew install uv" >&2; exit 1; }
[[ "$(uname -m)" == "arm64" ]] || { echo "Apple Silicon (arm64) is required for MLX." >&2; exit 1; }

# The standalone interpreter uv manages (relocatable by design).
uv python install --no-bin 3.12 >/dev/null
BASE="$(uv python find 3.12 --managed-python --system)"
BASE_ROOT="$(cd "$(dirname "$(readlink -f "$BASE")")/.." && pwd)"
[[ -f "$BASE_ROOT/lib/libpython3.12.dylib" ]] || { echo "unexpected Python layout: $BASE_ROOT" >&2; exit 1; }

rm -rf "$DEST/python"
mkdir -p "$DEST"
# Copy the interpreter without test suites and GUI toolkits the worker never uses.
rsync -a --exclude 'lib/python3.12/test/' --exclude 'lib/python3.12/idlelib/' \
  --exclude 'lib/python3.12/site-packages/' \
  --exclude 'lib/python3.12/tkinter/' --exclude 'lib/python3.12/turtledemo/' \
  --exclude 'lib/tcl*' --exclude 'lib/tk*' --exclude 'lib/itcl*' --exclude 'lib/thread*' \
  --exclude '__pycache__/' "$BASE_ROOT/" "$DEST/python/"
PY="$DEST/python/bin/python3"

# Exactly the locked versions, verified by hash.
REQ="$(mktemp -t gc-worker-req)"
trap 'rm -f "$REQ"' EXIT
(cd "$ROOT/worker" && uv export --locked --format requirements-txt --no-emit-project "${EXTRAS[@]}" -o "$REQ" >/dev/null)
uv pip install --python "$PY" --break-system-packages --require-hashes --no-cache -r "$REQ"
uv pip install --python "$PY" --break-system-packages --no-deps --no-cache "$ROOT/worker"

# uv records the build machine's paths in the library ID, sysconfig and
# the local worker install. Keep only relocatable metadata in the release.
LIB="$DEST/python/lib/libpython3.12.dylib"
install_name_tool -id @rpath/libpython3.12.dylib "$LIB"
codesign --force --sign - --timestamp=none "$LIB"
"$PY" -I -B - <<'PY'
import sys
from pathlib import Path

stdlib = Path(sys.base_prefix) / "lib/python3.12"
for config in stdlib.glob("_sysconfigdata*.py"):
    from sysconfig import get_config_vars
    prefix = get_config_vars()["BINDIR"].removesuffix("/bin")
    config.write_text("import sys\n" + config.read_text().replace(prefix, '" + sys.base_prefix + "'))
for dist in stdlib.glob("site-packages/gc_worker-*.dist-info"):
    (dist / "direct_url.json").unlink(missing_ok=True)
    record = dist / "RECORD"
    record.write_text("".join(row for row in record.read_text().splitlines(True)
                              if "/direct_url.json," not in row))
PY

# C/C++ headers are only for building extensions.
rm -rf "$DEST/python/include" "$DEST/python/lib/python3.12/site-packages/torch/include"

# Console scripts carry absolute shebangs of the build location; the app runs `python3 -m gc_worker`.
find "$DEST/python/bin" -type f ! -name 'python3*' -delete
find "$DEST/python/bin" -type l ! -name 'python3*' ! -name 'python' -delete

find "$DEST/python" -type f -name '*.pyc' -delete
"$PY" -I -B -c "import mlx.core as mx, gc_worker; print('Embedded worker OK, MLX device:', mx.default_device())"
du -sh "$DEST/python" | awk '{print "Size: " $1}'
