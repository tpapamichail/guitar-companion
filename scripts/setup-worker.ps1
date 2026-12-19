# Creates the isolated Python environment for the worker (worker\.venv) on Windows.
# Requires: uv (https://docs.astral.sh/uv/), ffmpeg on PATH (for M4A/AAC input).
#
#   scripts\setup-worker.ps1                        # torch-cpu backend (default)
#   scripts\setup-worker.ps1 -Backend torch-cuda    # NVIDIA GPU (CUDA wheels)
#
# Backends (worker/pyproject.toml extras, mutually exclusive):
#   torch-cpu   python-audio-separator, CPU wheels
#   torch-cuda  the same with CUDA wheels
# The MLX backend and the checkpoint converter exist only on Apple Silicon;
# use scripts/setup-worker.sh there.
[CmdletBinding()]
param(
    [ValidateSet('torch-cpu', 'torch-cuda')]
    [string]$Backend = 'torch-cpu'
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$worker = Join-Path (Split-Path -Parent $PSScriptRoot) 'worker'
Set-Location -LiteralPath $worker

if (-not (Get-Command uv -ErrorAction SilentlyContinue)) {
    throw 'uv is required: https://docs.astral.sh/uv/getting-started/installation/'
}
if (-not (Get-Command ffmpeg -ErrorAction SilentlyContinue)) {
    Write-Warning 'ffmpeg not found on PATH (needed for M4A/AAC input)'
}

& uv sync --locked --python 3.12 --extra $Backend
if ($LASTEXITCODE -ne 0) { throw "uv sync failed ($LASTEXITCODE)" }

$python = Join-Path $worker '.venv\Scripts\python.exe'
& $python -I -c "import torch, audio_separator, gc_worker; print('torch', torch.__version__, '| CUDA available:', torch.cuda.is_available())"
if ($LASTEXITCODE -ne 0) { throw "worker import check failed ($LASTEXITCODE)" }
Write-Host "Worker ready ($Backend): $python"
