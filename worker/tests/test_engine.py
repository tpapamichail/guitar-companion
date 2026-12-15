from pathlib import Path

import pytest

from gc_worker.engine import EngineError, SeparationEngine
from gc_worker.progress import CancelToken, JobCancelled


class FakeBackend:
    def __init__(self, fail=False, cancel_midway=False):
        self.loaded = []
        self.unloaded = 0
        self.fail = fail
        self.cancel_midway = cancel_midway

    def load(self, filename):
        self.loaded.append(filename)

    def unload(self):
        self.unloaded += 1

    def separate(self, input_path, output_dir, names, on_progress, token):
        if self.fail:
            raise RuntimeError("decoder exploded")
        on_progress(1, 2)
        if self.cancel_midway:
            token.cancel()
            raise JobCancelled()
        on_progress(2, 2)
        for stem in names.values():
            (Path(output_dir) / f"{stem}.wav").write_bytes(b"RIFF")


@pytest.fixture
def song(tmp_path):
    p = tmp_path / "song.wav"
    p.write_bytes(b"RIFF")
    return p


def run(engine, song, out, events, model="zfturbo-vocals-v1", token=None):
    return engine.separate(str(song), str(out), model, events.append, token or CancelToken())


def test_separate_returns_stem_paths_in_output_dir(tmp_path, song):
    backend = FakeBackend()
    engine = SeparationEngine(tmp_path / "models", backend)
    events = []
    result = run(engine, song, tmp_path / "out", events)
    assert result == {
        "vocals": str(tmp_path / "out" / "vocals.wav"),
        "instrumental": str(tmp_path / "out" / "instrumental.wav"),
    }
    assert backend.loaded == ["mel-roformer-zfturbo-vocals-v1-mlx"]


def test_separate_emits_stages_and_progress(tmp_path, song):
    events = []
    run(SeparationEngine(tmp_path / "m", FakeBackend()), song, tmp_path / "o", events)
    stages = [e["stage"] for e in events if e["type"] == "status"]
    assert stages == ["downloading_model", "separating", "finalizing"]
    fractions = [e["fraction"] for e in events if e["type"] == "progress"]
    assert fractions == [0.5, 1.0]


def test_installed_model_reports_loading_not_downloading(tmp_path, song):
    mdir = tmp_path / "m" / "mel-roformer-zfturbo-vocals-v1-mlx"
    mdir.mkdir(parents=True)
    (mdir / "model.safetensors").write_bytes(b"x")
    events = []
    run(SeparationEngine(tmp_path / "m", FakeBackend()), song, tmp_path / "o", events)
    assert events[0] == {"type": "status", "stage": "loading_model"}


def test_model_is_loaded_once_for_repeated_jobs(tmp_path, song):
    backend = FakeBackend()
    engine = SeparationEngine(tmp_path / "m", backend)
    run(engine, song, tmp_path / "o1", [])
    run(engine, song, tmp_path / "o2", [])
    assert backend.loaded == ["mel-roformer-zfturbo-vocals-v1-mlx"]


def test_unknown_model_is_rejected(tmp_path, song):
    with pytest.raises(EngineError) as exc:
        run(SeparationEngine(tmp_path, FakeBackend()), song, tmp_path / "o", [], model="nope")
    assert exc.value.code == "unknown_model"


def test_missing_input_is_rejected(tmp_path):
    with pytest.raises(EngineError) as exc:
        run(SeparationEngine(tmp_path, FakeBackend()), tmp_path / "missing.wav", tmp_path / "o", [])
    assert exc.value.code == "input_not_found"


def test_backend_failure_becomes_engine_error(tmp_path, song):
    with pytest.raises(EngineError) as exc:
        run(SeparationEngine(tmp_path, FakeBackend(fail=True)), song, tmp_path / "o", [])
    assert exc.value.code == "separation_failed"
    assert "decoder exploded" in str(exc.value)


def test_cancellation_removes_partial_output(tmp_path, song):
    out = tmp_path / "o"
    with pytest.raises(JobCancelled):
        run(SeparationEngine(tmp_path, FakeBackend(cancel_midway=True)), song, out, [])
    assert not out.exists()


def test_existing_output_dir_is_refused(tmp_path, song):
    out = tmp_path / "o"
    out.mkdir()
    with pytest.raises(EngineError) as exc:
        run(SeparationEngine(tmp_path, FakeBackend()), song, out, [])
    assert exc.value.code == "output_exists"
