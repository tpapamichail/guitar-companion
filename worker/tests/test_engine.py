from pathlib import Path

import pytest

from gc_worker.engine import EngineError, SeparationEngine
from gc_worker.progress import CancelToken, JobCancelled


class FakeBackend:
    device = "cpu"
    capabilities = frozenset()

    def __init__(self, fail=False, cancel_midway=False, load_behaviour="ok", model_dir=None, name="mlx"):
        self.name = name
        self.loaded = []
        self.unloaded = 0
        self.fail = fail
        self.cancel_midway = cancel_midway
        self.load_behaviour = load_behaviour
        self.model_dir = model_dir

    def load(self, filename, on_progress, token):
        on_progress(50, 100)
        if self.load_behaviour in ("fail", "cancel"):
            # simulate a partially downloaded checkpoint
            (Path(self.model_dir) / "partial.ckpt").write_bytes(b"half")
            if self.load_behaviour == "cancel":
                token.cancel()
                raise JobCancelled()
            raise RuntimeError("network down")
        on_progress(100, 100)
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
    progress = [(e["stage"], e["fraction"]) for e in events if e["type"] == "progress"]
    assert progress == [("downloading_model", 0.5), ("downloading_model", 1.0),
                        ("separating", 0.5), ("separating", 1.0)]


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


def test_failed_model_load_removes_partial_downloads(tmp_path, song):
    models = tmp_path / "models"
    models.mkdir()
    (models / "keep.safetensors").write_bytes(b"ok")
    engine = SeparationEngine(models, FakeBackend(load_behaviour="fail", model_dir=models))
    with pytest.raises(EngineError) as exc:
        run(engine, song, tmp_path / "o", [])
    assert exc.value.code == "model_load_failed"
    assert sorted(p.name for p in models.iterdir()) == ["keep.safetensors"]


def test_cancelled_model_load_removes_partial_downloads(tmp_path, song):
    models = tmp_path / "models"
    models.mkdir()
    engine = SeparationEngine(models, FakeBackend(load_behaviour="cancel", model_dir=models))
    with pytest.raises(JobCancelled):
        run(engine, song, tmp_path / "o", [])
    assert list(models.iterdir()) == []
    assert not (tmp_path / "o").exists()


def test_conversion_model_without_converter_is_rejected(tmp_path, song):
    engine = SeparationEngine(tmp_path, FakeBackend(), converter_available=False)
    with pytest.raises(EngineError) as exc:
        run(engine, song, tmp_path / "o", [], model="bs-roformer-sw")
    assert exc.value.code == "converter_missing"


def test_six_stem_model_returns_all_six_stems(tmp_path, song):
    engine = SeparationEngine(tmp_path / "m", FakeBackend(), converter_available=True)
    result = run(engine, song, tmp_path / "o", [], model="bs-roformer-sw")
    assert list(result) == ["vocals", "drums", "bass", "guitar", "piano", "other"]


class WavBackend(FakeBackend):
    """Writes a constant-valued 16-bit stereo WAV per stem (value = index * 0.01)."""

    def separate(self, input_path, output_dir, names, on_progress, token):
        import wave
        self.names = dict(names)
        for i, stem in enumerate(names.values(), start=1):
            value = int(i * 0.01 * 32767).to_bytes(2, "little", signed=True)
            with wave.open(str(Path(output_dir) / f"{stem}.wav"), "wb") as w:
                w.setnchannels(2)
                w.setsampwidth(2)
                w.setframerate(44100)
                w.writeframes(value * 2 * 8)


def test_vocals_max_mixes_non_vocal_stems_into_instrumental(tmp_path, song):
    import wave
    backend = WavBackend()
    engine = SeparationEngine(tmp_path / "m", backend, converter_available=True)
    result = run(engine, song, tmp_path / "o", [], model="bs-roformer-sw-vocals")
    assert result == {
        "vocals": str(tmp_path / "o" / "vocals.wav"),
        "instrumental": str(tmp_path / "o" / "instrumental.wav"),
    }
    assert list(backend.names) == ["vocals", "drums", "bass", "guitar", "piano", "other"]
    assert backend.loaded == ["BS-Roformer-SW.ckpt"]
    assert sorted(p.name for p in (tmp_path / "o").iterdir()) == ["instrumental.wav", "vocals.wav"]
    with wave.open(result["instrumental"]) as w:
        first = int.from_bytes(w.readframes(1)[:2], "little", signed=True)
    # drums..other were written with 0.02 + 0.03 + 0.04 + 0.05 + 0.06 = 0.20
    assert abs(first / 32767 - 0.20) < 5 / 32767


def test_switching_between_sw_modes_does_not_reload_the_model(tmp_path, song):
    backend = WavBackend()
    engine = SeparationEngine(tmp_path / "m", backend, converter_available=True)
    run(engine, song, tmp_path / "o1", [], model="bs-roformer-sw")
    run(engine, song, tmp_path / "o2", [], model="bs-roformer-sw-vocals")
    assert backend.loaded == ["BS-Roformer-SW.ckpt"]
    assert backend.unloaded == 0


def test_models_come_from_the_backend_catalog(tmp_path, song):
    engine = SeparationEngine(tmp_path, FakeBackend(name="torch"), converter_available=False)
    with pytest.raises(EngineError) as exc:
        run(engine, song, tmp_path / "o", [])  # zfturbo-vocals-v1 is MLX-only
    assert exc.value.code == "unknown_model"


def test_torch_models_never_need_the_converter(tmp_path, song):
    backend = FakeBackend(name="torch")
    engine = SeparationEngine(tmp_path / "m", backend, converter_available=False)
    result = run(engine, song, tmp_path / "o", [], model="htdemucs")
    assert list(result) == ["vocals", "drums", "bass", "other"]
    assert backend.loaded == ["htdemucs.yaml"]


def test_unavailable_backend_fails_the_job_with_its_reason_and_leaves_nothing(tmp_path, song):
    from gc_worker.backends import BackendStatus, UnavailableBackend
    backend = UnavailableBackend(BackendStatus.unavailable("mlx", "No module named 'mlx'"))
    out = tmp_path / "o"
    with pytest.raises(EngineError) as exc:
        run(SeparationEngine(tmp_path / "m", backend, converter_available=False), song, out, [])
    assert exc.value.code == "model_load_failed"
    assert "No module named 'mlx'" in str(exc.value)
    assert not out.exists()
