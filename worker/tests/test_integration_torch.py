"""Real end-to-end test: spawns the worker and separates audio with PyTorch on CPU.

Requires the torch extra (``uv sync --extra torch-cpu``) and network on
first run (84 MB HT-Demucs download) unless GC_TEST_MODEL_DIR points to a
cache that already holds it. Run with: pytest -m integration_torch
"""

import json
import os
import subprocess
import sys
import time
import wave
from pathlib import Path

import pytest

pytestmark = pytest.mark.integration_torch

WORKER_DIR = Path(__file__).resolve().parents[1]


def make_wav(path: Path, seconds: float, rate: int = 44100) -> None:
    import numpy as np
    t = np.arange(int(seconds * rate)) / rate
    tone = 0.3 * np.sin(2 * np.pi * 220 * t) + 0.05 * np.random.default_rng(0).standard_normal(t.size)
    stereo = np.stack([tone, 0.5 * tone], axis=1)
    pcm = (np.clip(stereo, -1, 1) * 32767).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())


@pytest.fixture(scope="module")
def model_dir(tmp_path_factory):
    env = os.environ.get("GC_TEST_MODEL_DIR")
    return Path(env) if env else tmp_path_factory.mktemp("models")


def spawn(model_dir: Path) -> subprocess.Popen:
    return subprocess.Popen(
        [sys.executable, "-I", "-m", "gc_worker", "--model-dir", str(model_dir),
         "--backend", "torch", "--device", "cpu"],
        cwd=WORKER_DIR, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL, text=True, bufsize=1,
        env={**os.environ, "PYTHONPATH": str(WORKER_DIR)},
    )


def send(proc, obj):
    proc.stdin.write(json.dumps(obj) + "\n")
    proc.stdin.flush()


def read_until(proc, types):
    seen = []
    while True:
        line = proc.stdout.readline()
        assert line, f"worker closed stdout; events so far: {seen}"
        ev = json.loads(line)
        seen.append(ev)
        if ev["type"] in types:
            return ev, seen


def test_worker_separates_four_stems_on_cpu(tmp_path, model_dir):
    from gc_worker.stem_mix import IEEE_FLOAT, read_wav
    song = tmp_path / "song.wav"
    make_wav(song, seconds=10)
    proc = spawn(model_dir)
    try:
        send(proc, {"type": "hello", "id": "h"})
        hello, _ = read_until(proc, {"hello"})
        assert (hello["backend"], hello["device"], hello["mlx_device"]) == ("torch", "cpu", "unavailable")
        assert "startup_error" not in hello

        out = tmp_path / "stems"
        started = time.monotonic()
        send(proc, {"type": "separate", "id": "j", "input": str(song), "output_dir": str(out), "model": "htdemucs"})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        print(f"\nhtdemucs on CPU, 10 s clip: {time.monotonic() - started:.1f} s wall, "
              f"elapsed_s={result.get('elapsed_s')}")
        assert result["type"] == "result", events[-3:]
        assert list(result["stems"]) == ["vocals", "drums", "bass", "other"]
        assert sorted(p.name for p in out.iterdir()) == ["bass.wav", "drums.wav", "other.wav", "vocals.wav"]
        formats = {read_wav(Path(p))[0] for p in result["stems"].values()}
        lengths = {read_wav(Path(p))[1].size for p in result["stems"].values()}
        assert [(f.tag, f.channels, f.rate, f.bits) for f in formats] == [(IEEE_FLOAT, 2, 44100, 32)]
        assert lengths == {10 * 44100 * 2}
        assert any(e["type"] == "progress" and e["stage"] == "separating" for e in events)
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(60) == 0
    finally:
        proc.kill()


def test_worker_cancels_a_running_cpu_job_and_leaves_nothing(tmp_path, model_dir):
    song = tmp_path / "long.wav"
    make_wav(song, seconds=120)
    proc = spawn(model_dir)
    try:
        out = tmp_path / "stems"
        send(proc, {"type": "separate", "id": "c", "input": str(song), "output_dir": str(out), "model": "htdemucs"})
        read_until(proc, {"progress"})
        send(proc, {"type": "cancel", "id": "c"})
        ev, _ = read_until(proc, {"result", "error", "cancelled"})
        assert ev["type"] == "cancelled"
        assert not out.exists()
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(60) == 0
    finally:
        proc.kill()
