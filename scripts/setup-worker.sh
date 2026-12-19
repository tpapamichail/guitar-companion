#!/usr/bin/env bash
# Creates the isolated Python environment for the worker (worker/.venv).
# Requires: uv (https://docs.astral.sh/uv/), ffmpeg on PATH (for M4A/AAC input).
#
#   scripts/setup-worker.sh                         # torch-cpu backend (+ MLX and converter on Apple Silicon)
#   scripts/setup-worker.sh --backend torch-cuda    # NVIDIA GPU (Linux x64)
#   scripts/setup-worker.sh --without-converter     # Apple Silicon: skip the checkpoint converter
#
# Backends (worker/pyproject.toml extras, mutually exclusive):
#   torch-cpu   python-audio-separator, CPU wheels (default)
#   torch-cuda  the same with CUDA wheels (not available on macOS)
# On Apple Silicon the MLX backend is always installed as well.
#
# The converter (extra "convert", Apple Silicon only) is needed once per
# PyTorch-checkpoint model (6-stem BS-RoFormer SW, 4-stem HT-Demucs) to produce
# MLX safetensors; separation never uses it.
set -euo pipefail
SCRIPT="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
cd "$(dirname "$SCRIPT")/../worker"

usage() { sed -n '2,16p' "$SCRIPT" | sed 's/^# \{0,1\}//' >&2; exit 2; }

BACKEND="torch-cpu"
CONVERTER=1
while [[ $# -gt 0 ]]; do
  case "$1" in
    --backend)
      [[ $# -ge 2 ]] || usage
      BACKEND="$2"; shift 2 ;;
    --backend=*) BACKEND="${1#--backend=}"; shift ;;
    --without-converter) CONVERTER=0; shift ;;
    -h|--help) usage ;;
    *) echo "Unknown argument: $1" >&2; usage ;;
  esac
done

case "$BACKEND" in
  torch-cpu|torch-cuda) ;;
  *) echo "Unknown backend '$BACKEND' (expected torch-cpu or torch-cuda)." >&2; exit 2 ;;
esac

APPLE_SILICON=0
[[ "$(uname -s)" == "Darwin" && "$(uname -m)" == "arm64" ]] && APPLE_SILICON=1
if [[ "$BACKEND" == "torch-cuda" && "$(uname -s)" == "Darwin" ]]; then
  echo "torch-cuda is not available on macOS; use torch-cpu." >&2; exit 2
fi

command -v uv >/dev/null || { echo "uv is required: https://docs.astral.sh/uv/getting-started/installation/" >&2; exit 1; }
command -v ffmpeg >/dev/null || echo "warning: ffmpeg not found on PATH (needed for M4A/AAC input)" >&2

EXTRAS=(--extra "$BACKEND")
[[ "$APPLE_SILICON" == 1 && "$CONVERTER" == 1 ]] && EXTRAS+=(--extra convert)
uv sync --locked --python 3.12 "${EXTRAS[@]}"

if [[ "$APPLE_SILICON" == 1 ]]; then
  .venv/bin/python -I -c "import mlx.core as mx, gc_worker; print('MLX device:', mx.default_device())"
fi
.venv/bin/python -I -c "import torch, audio_separator, gc_worker; print('torch', torch.__version__, '| CUDA available:', torch.cuda.is_available())"
echo "Worker ready ($BACKEND): $(pwd)/.venv/bin/python"
