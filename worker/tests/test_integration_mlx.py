"""Real end-to-end test: spawns the worker and separates audio on the MLX GPU.

Requires network on first run (68 MB model download) unless GC_TEST_MODEL_DIR
points to a cache that already contains the model. Run with: pytest -m integration
"""

import json
import os
import subprocess
import sys
import wave
from pathlib import Path

import pytest

pytestmark = pytest.mark.integration

WORKER_DIR = Path(__file__).resolve().parents[1]


def make_wav(path: Path, seconds: float = 6.0, rate: int = 44100) -> None:
    import numpy as np
    t = np.arange(int(seconds * rate)) / rate
    tone = 0.3 * np.sin(2 * np.pi * 220 * t) + 0.05 * np.random.default_rng(0).standard_normal(t.size)
    stereo = np.stack([tone, tone], axis=1)
    pcm = (np.clip(stereo, -1, 1) * 32767).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())


def frames(path: str) -> int:
    with wave.open(path) as w:
        return w.getnframes()


@pytest.fixture(scope="module")
def model_dir(tmp_path_factory):
    env = os.environ.get("GC_TEST_MODEL_DIR")
    return Path(env) if env else tmp_path_factory.mktemp("models")


def spawn(model_dir: Path) -> subprocess.Popen:
    return subprocess.Popen(
        [sys.executable, "-I", "-m", "gc_worker", "--model-dir", str(model_dir)],
        cwd=WORKER_DIR, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL, text=True, bufsize=1,
        env={**os.environ, "PYTHONPATH": str(WORKER_DIR)},
    )


def send(proc, obj):
    proc.stdin.write(json.dumps(obj) + "\n")
    proc.stdin.flush()


def read_until(proc, types, timeout_lines=100000):
    seen = []
    for _ in range(timeout_lines):
        line = proc.stdout.readline()
        assert line, f"worker closed stdout; events so far: {seen}"
        ev = json.loads(line)
        seen.append(ev)
        if ev["type"] in types:
            return ev, seen
    raise AssertionError("no terminal event")


def test_worker_separates_vocals_on_gpu(tmp_path, model_dir):
    song = tmp_path / "song.wav"
    make_wav(song, seconds=30)  # multi-chunk: progress is measurable
    proc = spawn(model_dir)
    try:
        send(proc, {"type": "hello", "id": "h"})
        hello, _ = read_until(proc, {"hello"})
        assert hello["protocol"] == 1
        assert hello["mlx_device"].startswith("gpu")

        out = tmp_path / "stems"
        send(proc, {"type": "separate", "id": "j", "input": str(song),
                    "output_dir": str(out), "model": "zfturbo-vocals-v1"})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        assert result["type"] == "result", events[-3:]
        assert set(result["stems"]) == {"vocals", "instrumental"}
        assert frames(result["stems"]["vocals"]) == frames(str(song))
        assert frames(result["stems"]["instrumental"]) == frames(str(song))
        assert any(e["type"] == "progress" for e in events)
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()


def test_worker_reuses_loaded_model_for_a_second_job(tmp_path, model_dir):
    song = tmp_path / "song.wav"
    make_wav(song, seconds=6)
    proc = spawn(model_dir)
    try:
        for rid in ("first", "second"):
            send(proc, {"type": "separate", "id": rid, "input": str(song),
                        "output_dir": str(tmp_path / rid), "model": "zfturbo-vocals-v1"})
            result, events = read_until(proc, {"result", "error", "cancelled"})
            assert result["type"] == "result", events[-3:]
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()


def test_worker_cancels_running_job(tmp_path, model_dir):
    song = tmp_path / "long.wav"
    make_wav(song, seconds=120)
    proc = spawn(model_dir)
    try:
        out = tmp_path / "stems"
        send(proc, {"type": "separate", "id": "c", "input": str(song),
                    "output_dir": str(out), "model": "zfturbo-vocals-v1"})
        read_until(proc, {"progress"})
        send(proc, {"type": "cancel", "id": "c"})
        ev, _ = read_until(proc, {"result", "error", "cancelled"})
        assert ev["type"] == "cancelled"
        assert not out.exists()
    finally:
        proc.kill()


def test_worker_separates_six_stems_on_gpu(tmp_path, model_dir):
    if not (model_dir / "BS-Roformer-SW.safetensors").exists():
        pytest.skip("BS-Roformer-SW not converted in GC_TEST_MODEL_DIR (700 MB download)")
    song = tmp_path / "band.wav"
    make_wav(song, seconds=20)
    proc = spawn(model_dir)
    try:
        send(proc, {"type": "separate", "id": "b", "input": str(song),
                    "output_dir": str(tmp_path / "stems6"), "model": "bs-roformer-sw"})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        assert result["type"] == "result", events[-3:]
        assert list(result["stems"]) == ["vocals", "drums", "bass", "guitar", "piano", "other"]
        assert {frames(p) for p in result["stems"].values()} == {frames(str(song))}
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()


@pytest.mark.parametrize("model_id", ["htdemucs", "htdemucs-ft"])
def test_worker_separates_four_stems_on_gpu(tmp_path, model_dir, model_id):
    from gc_worker.catalog import converter_available, find_model, is_installed
    if not is_installed(find_model(model_id), model_dir) and not converter_available():
        pytest.skip(f"{model_id} not converted and the converter extra is not installed")
    song = tmp_path / "band.wav"
    make_wav(song, seconds=20)
    proc = spawn(model_dir)
    try:
        send(proc, {"type": "separate", "id": "d", "input": str(song),
                    "output_dir": str(tmp_path / "stems4"), "model": model_id})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        assert result["type"] == "result", events[-3:]
        assert list(result["stems"]) == ["vocals", "drums", "bass", "other"]
        assert {frames(p) for p in result["stems"].values()} == {frames(str(song))}
        assert is_installed(find_model(model_id), model_dir)
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()


def test_worker_separates_vocals_at_max_quality_with_sw(tmp_path, model_dir):
    if not (model_dir / "BS-Roformer-SW.safetensors").exists():
        pytest.skip("BS-Roformer-SW not converted in GC_TEST_MODEL_DIR (700 MB download)")
    import numpy as np
    song = tmp_path / "band.wav"
    make_wav(song, seconds=20)
    out = tmp_path / "stems2"
    proc = spawn(model_dir)
    try:
        send(proc, {"type": "separate", "id": "v", "input": str(song),
                    "output_dir": str(out), "model": "bs-roformer-sw-vocals"})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        assert result["type"] == "result", events[-3:]
        assert list(result["stems"]) == ["vocals", "instrumental"]
        assert sorted(p.name for p in out.iterdir()) == ["instrumental.wav", "vocals.wav"]
        assert {frames(p) for p in result["stems"].values()} == {frames(str(song))}

        def pcm(path):
            with wave.open(str(path)) as w:
                return np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float64)
        # The same model in six-stem mode: instrumental must be the sum of
        # its non-vocal stems, and vocals must be its vocal stem.
        send(proc, {"type": "separate", "id": "b", "input": str(song),
                    "output_dir": str(tmp_path / "stems6"), "model": "bs-roformer-sw"})
        six, events = read_until(proc, {"result", "error", "cancelled"})
        assert six["type"] == "result", events[-3:]
        others = sum(pcm(p) for stem, p in six["stems"].items() if stem != "vocals")
        assert np.abs(pcm(result["stems"]["instrumental"]) - others).max() <= 2
        assert np.array_equal(pcm(result["stems"]["vocals"]), pcm(six["stems"]["vocals"]))
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()


def test_studio_six_stem_reconstruction_on_gpu(tmp_path, model_dir):
    if not os.environ.get("GC_STUDIO_INTEGRATION"):
        pytest.skip("Set GC_STUDIO_INTEGRATION=1 to download Studio weights")
    import numpy as np
    from gc_worker.stem_mix import read_wav
    song = tmp_path / "band.wav"
    make_wav(song, seconds=14)
    proc = spawn(model_dir)
    try:
        out = tmp_path / "studio"
        send(proc, {"type": "separate", "id": "studio", "input": str(song),
                    "output_dir": str(out), "model": "studio-band6"})
        result, events = read_until(proc, {"result", "error", "cancelled"})
        assert result["type"] == "result", events[-5:]
        assert list(result["stems"]) == ["vocals", "drums", "bass", "guitar", "piano", "other"]
        stems = [read_wav(Path(p))[1] for p in result["stems"].values()]
        assert len(list(out.iterdir())) == 6
        np.testing.assert_allclose(sum(stems), read_wav(song)[1] / 32768, atol=2e-5)
        send(proc, {"type": "shutdown", "id": "s"})
        assert proc.wait(30) == 0
    finally:
        proc.kill()
