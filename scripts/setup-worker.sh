#!/usr/bin/env bash
# Creates the isolated Python environment for the MLX worker (worker/.venv).
# Requires: uv (https://docs.astral.sh/uv/), Apple Silicon, ffmpeg on PATH.
#
#   scripts/setup-worker.sh                    # with the checkpoint converter (PyTorch + demucs, ~600 MB)
#   scripts/setup-worker.sh --without-converter
#
# The converter is needed once per PyTorch-checkpoint model (6-stem BS-RoFormer
# SW, 4-stem HT-Demucs) to produce MLX safetensors; separation never uses it.
set -euo pipefail
cd "$(dirname "$0")/../worker"
[[ "$(uname -m)" == "arm64" ]] || { echo "Apple Silicon (arm64) is required for MLX." >&2; exit 1; }
command -v uv >/dev/null || { echo "uv is required: brew install uv" >&2; exit 1; }
command -v ffmpeg >/dev/null || echo "warning: ffmpeg not found on PATH (brew install ffmpeg)" >&2
EXTRAS=(--extra convert)
[[ "${1:-}" == "--without-converter" ]] && EXTRAS=()
uv sync --locked --python 3.12 "${EXTRAS[@]}"
.venv/bin/python -I -c "import mlx.core as mx, gc_worker; print('MLX device:', mx.default_device())"
echo "Worker ready: $(pwd)/.venv/bin/python"
