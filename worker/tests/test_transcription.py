import io
import json
from pathlib import Path
from types import SimpleNamespace

import pytest

from gc_worker.engine import EngineError, SeparationEngine
from gc_worker.progress import CancelToken, JobCancelled
from gc_worker.protocol import ProtocolError, decode_request
from gc_worker.backends import BackendStatus
from gc_worker.server import Server

REQUEST = {"type": "transcribe", "input": "/music/vocals.wav", "id": "t1", "language": "el"}


def test_transcription_request():
    assert decode_request(json.dumps(REQUEST)) == REQUEST


@pytest.mark.parametrize("changes", [{"language": "xx"}, {"input": "relative"}, {"language": None}])
def test_bad_request(changes):
    with pytest.raises(ProtocolError):
        decode_request(json.dumps(REQUEST | changes))


def test_server_routes_transcription_without_a_separation(tmp_path):
    class Engine:
        def transcribe(self, path, language, token):
            assert path == REQUEST["input"] and language == "el"
            return [{"word": "Hello", "start": 2.5, "end": 3.0}]

    out = io.StringIO()
    status = BackendStatus(name="mlx", available=True, device="gpu:0",
                           capabilities=frozenset({"transcription"}))
    server = Server(Engine(), tmp_path, out, status=status)
    server.handle_line(json.dumps({"type": "hello", "id": "h"}))
    server.handle_line(json.dumps(REQUEST))
    assert server.wait_idle(3)
    server.handle_line(json.dumps({"type": "shutdown", "id": "s"}))
    events = [json.loads(line) for line in out.getvalue().splitlines()]
    assert events[0]["transcription"] is True
    assert events[-1] == {"type": "transcription", "id": "t1",
                          "words": [{"word": "Hello", "start": 2.5, "end": 3.0}]}


def test_transcription_uses_local_stem_and_keeps_word_times(tmp_path, monkeypatch):
    from gc_worker import transcription

    path = tmp_path / "voice ; $.wav"
    path.touch()
    class Model:
        def generate(self, audio, **kwargs):
            assert Path(audio) == path
            assert kwargs == dict(language="el", word_timestamps=True, transcript_mode="verbatim")
            return SimpleNamespace(segments=[
                {"words": [{"word": "Hello", "start": 1.2, "end": 2.1, "extra": 0}]},
                {"words": [{"word": "world", "start": 42.0, "end": 42.3}]},
            ])

    monkeypatch.setattr(transcription, "load_model", lambda folder: Model())
    engine = SeparationEngine(tmp_path, None)
    words = engine.transcribe(str(path), "el", CancelToken())
    assert words == [{"word": "Hello", "start": 1.2, "end": 2.1},
                     {"word": "world", "start": 42.0, "end": 42.3}]


def test_missing_or_cancelled_input_never_loads_model(tmp_path):
    engine = SeparationEngine(tmp_path, None)
    path = tmp_path / "vocals.wav"
    with pytest.raises(EngineError, match="not found"):
        engine.transcribe(str(path), "en", CancelToken())
    path.touch()
    token = CancelToken()
    token.cancel()
    with pytest.raises(JobCancelled):
        engine.transcribe(str(path), "auto", token)


def test_installed_snapshot_needs_no_network(tmp_path, monkeypatch):
    from gc_worker import transcription

    calls = []
    def fetch(**kwargs):
        calls.append(kwargs)
        return str(tmp_path)

    monkeypatch.setattr(transcription, "snapshot_download", fetch)
    path = transcription.model_path(tmp_path)
    assert calls[0]["repo_id"] == "mlx-community/cohere-transcribe-2.0-nano-8bit"
    assert len(calls[0]["revision"]) == 40
    for name in transcription.FILES:
        file = path / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(b"fixture")
    assert transcription.model_path(tmp_path) == path
    assert len(calls) == 1
