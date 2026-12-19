"""The worker entry point: flags, backend selection and start without MLX."""

import json
import subprocess
import sys
from pathlib import Path

import pytest

from gc_worker.__main__ import parse_args

WORKER_DIR = Path(__file__).resolve().parents[1]

# Runs the worker with an import blocker for the given top-level packages,
# as if they were not installed (e.g. MLX on Windows or Linux).
LAUNCHER = """
import runpy, sys
blocked = set(sys.argv[1].split(",")) - {""}

class Blocker:
    def find_spec(self, name, path=None, target=None):
        if name.split(".")[0] in blocked:
            raise ModuleNotFoundError(f"No module named {name!r} (blocked)", name=name)
        return None

sys.meta_path.insert(0, Blocker())
sys.argv = ["gc_worker"] + sys.argv[2:]
runpy.run_module("gc_worker", run_name="__main__", alter_sys=True)
"""


def run_worker(model_dir, *flags, blocked=()):
    requests = [{"type": "hello", "id": "h"}, {"type": "list_models", "id": "l"},
                {"type": "transcribe", "id": "t", "input": "/v.wav", "language": "en"},
                {"type": "shutdown", "id": "s"}]
    proc = subprocess.run(
        [sys.executable, "-c", LAUNCHER, ",".join(blocked), "--model-dir", str(model_dir), *flags],
        cwd=WORKER_DIR, input="".join(json.dumps(r) + "\n" for r in requests),
        capture_output=True, text=True, timeout=120,
    )
    assert proc.returncode == 0, proc.stderr
    # stdout carries protocol events only.
    return [json.loads(line) for line in proc.stdout.splitlines()], proc.stderr


def test_flags_default_to_automatic_backend_and_device():
    args = parse_args(["--model-dir", "/m"])
    assert (args.model_dir, args.backend, args.device) == ("/m", "auto", "auto")


def test_flags_accept_backend_and_device():
    args = parse_args(["--model-dir", "/m", "--backend", "torch", "--device", "cuda"])
    assert (args.backend, args.device) == ("torch", "cuda")


@pytest.mark.parametrize("flags", [["--backend", "onnx"], ["--device", "tpu"], []])
def test_flags_reject_unknown_values_and_require_the_model_dir(flags):
    with pytest.raises(SystemExit):
        parse_args((["--model-dir", "/m"] if flags else []) + flags)


def test_worker_starts_and_answers_without_any_backend(tmp_path):
    events, _ = run_worker(tmp_path, "--backend", "mlx", blocked=("mlx", "mlx_audio_separator", "mlx_audio"))
    hello, models, refused = events
    assert hello["type"] == "hello" and hello["protocol"] == 1
    assert hello["backend"] == "mlx" and hello["device"] == "unavailable"
    assert hello["mlx_device"] == "unavailable" and hello["transcription"] is False
    assert "mlx" in hello["startup_error"]
    assert models["type"] == "models" and models["models"]
    assert not any(m["available"] for m in models["models"])
    assert refused["code"] == "transcription_unsupported"


def test_worker_never_imports_mlx_for_the_torch_backend(tmp_path):
    events, _ = run_worker(tmp_path, "--backend", "torch", blocked=("mlx", "mlx_audio_separator", "mlx_audio"))
    hello, models = events[:2]
    assert hello["backend"] == "torch" and hello["mlx_device"] == "unavailable"
    # Whisper transcription needs transformers, never mlx-audio.
    from gc_worker.torch_backend import _transcription_available
    assert hello["transcription"] is (hello["device"] != "unavailable" and _transcription_available())
    from gc_worker.catalog import CATALOGS
    assert [m["id"] for m in models["models"]] == [m.id for m in CATALOGS["torch"]]


def test_worker_reports_mlx_on_apple_silicon(tmp_path):
    pytest.importorskip("mlx_audio_separator")
    events, _ = run_worker(tmp_path, "--device", "cpu")
    hello = events[0]
    assert hello["backend"] == "mlx" and hello["device"] == "cpu:0" == hello["mlx_device"]
    assert hello["transcription"] is True and hello["separator_version"] == "0.1.20"
    assert "startup_error" not in hello
