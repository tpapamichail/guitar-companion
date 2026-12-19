"""Whisper (transformers) transcription for the torch backend, with fakes.

Verified in worker/.venv (transformers 5.27.1, openai/whisper-small): the
ASR pipeline with ``return_timestamps="word"`` returns
``{"chunks": [{"text": " Hello", "timestamp": (0.0, 0.26)}, …]}``.
"""

from pathlib import Path

import numpy as np
import pytest

from gc_worker import whisper_transcription as whisper
from gc_worker.engine import EngineError, SeparationEngine
from gc_worker.progress import CancelToken, JobCancelled


class FakePipeline:
    def __init__(self, chunks, token=None):
        self.chunks = chunks
        self.calls = []
        self.token = token

    def __call__(self, inputs, **kwargs):
        self.calls.append((inputs, kwargs))
        if self.token is not None:
            self.token.cancel()
        return {"text": "", "chunks": self.chunks}


@pytest.fixture
def vocals(tmp_path):
    path = tmp_path / "voice ; $.wav"
    path.touch()
    return path


def install(monkeypatch, tmp_path, pipeline):
    built = []

    def build(model_path, device):
        built.append((model_path, device))
        return pipeline

    monkeypatch.setattr(whisper, "model_path", lambda folder: tmp_path / "whisper")
    monkeypatch.setattr(whisper, "build_pipeline", build)
    monkeypatch.setattr(whisper, "load_audio", lambda path: np.zeros(16000, dtype=np.float32))
    return built


def test_words_keep_source_seconds_and_drop_untimed_entries(tmp_path, monkeypatch, vocals):
    pipeline = FakePipeline([{"text": " Hello", "timestamp": (1.2, 2.1)},
                             {"text": " world,", "timestamp": (42.0, 42.3)},
                             {"text": " ", "timestamp": (43.0, 43.1)},
                             {"text": " tail", "timestamp": (44.0, None)},
                             {"text": " nan", "timestamp": (float("nan"), 45.0)}])
    built = install(monkeypatch, tmp_path, pipeline)
    words = whisper.transcribe(tmp_path, str(vocals), "el", CancelToken(), device="cuda:0")
    assert words == [{"word": "Hello", "start": 1.2, "end": 2.1},
                     {"word": "world,", "start": 42.0, "end": 42.3}]
    assert built == [(tmp_path / "whisper", "cuda:0")]
    (inputs, kwargs), = pipeline.calls
    assert inputs["sampling_rate"] == 16000
    assert kwargs["return_timestamps"] == "word"
    assert kwargs["generate_kwargs"] == {"language": "el", "task": "transcribe"}


def test_auto_language_lets_whisper_detect_it(tmp_path, monkeypatch, vocals):
    pipeline = FakePipeline([])
    install(monkeypatch, tmp_path, pipeline)
    whisper.transcribe(tmp_path, str(vocals), "auto", CancelToken(), device="cpu")
    assert pipeline.calls[0][1]["generate_kwargs"] == {"task": "transcribe"}


def test_cancellation_is_checked_before_loading_and_after_inference(tmp_path, monkeypatch, vocals):
    token = CancelToken()
    built = install(monkeypatch, tmp_path, FakePipeline([], token=token))
    with pytest.raises(JobCancelled):
        whisper.transcribe(tmp_path, str(vocals), "en", token, device="cpu")
    assert len(built) == 1
    built.clear()
    with pytest.raises(JobCancelled):
        whisper.transcribe(tmp_path, str(vocals), "en", token, device="cpu")
    assert built == []


def test_installed_snapshot_needs_no_network(tmp_path, monkeypatch):
    calls = []

    def fetch(**kwargs):
        calls.append(kwargs)
        return kwargs["local_dir"]

    monkeypatch.setattr(whisper, "snapshot_download", fetch)
    path = whisper.model_path(tmp_path)
    assert calls[0]["repo_id"] == "openai/whisper-small"
    assert len(calls[0]["revision"]) == 40 and calls[0]["token"] is False
    assert path.is_relative_to(tmp_path)
    for name in whisper.FILES:
        (path / name).parent.mkdir(parents=True, exist_ok=True)
        (path / name).write_bytes(b"fixture")
    assert whisper.model_path(tmp_path) == path
    assert len(calls) == 1


def test_engine_uses_the_backend_transcriber_when_it_has_one(tmp_path, vocals):
    class Backend:
        name = "torch"

        def __init__(self):
            self.unloaded = 0

        def unload(self):
            self.unloaded += 1

        def transcribe(self, path, language, token):
            return [{"word": "hi", "start": 0.0, "end": 0.5, "path": path, "language": language}]

    engine = SeparationEngine(tmp_path, Backend(), converter_available=False)
    words = engine.transcribe(str(vocals), "de", CancelToken())
    assert words == [{"word": "hi", "start": 0.0, "end": 0.5, "path": str(vocals), "language": "de"}]


def test_engine_wraps_backend_transcriber_failures(tmp_path, vocals):
    class Backend:
        name = "torch"

        def transcribe(self, *args):
            raise RuntimeError("no network")

    engine = SeparationEngine(tmp_path, Backend(), converter_available=False)
    with pytest.raises(EngineError, match="no network") as info:
        engine.transcribe(str(vocals), "en", CancelToken())
    assert info.value.code == "transcription_failed"


def test_torch_backend_transcribes_on_its_device(tmp_path, monkeypatch, vocals):
    from gc_worker import torch_backend
    calls = []
    monkeypatch.setattr(whisper, "transcribe",
                        lambda folder, path, language, token, device: calls.append((folder, path, language, device)) or [])
    backend = torch_backend.TorchBackend(tmp_path / "models", device="cuda:0")
    assert backend.transcribe(str(vocals), "fr", CancelToken()) == []
    assert calls == [(tmp_path / "models", str(vocals), "fr", "cuda:0")]
