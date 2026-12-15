import io
import json
import threading

from gc_worker.engine import EngineError
from gc_worker.progress import JobCancelled
from gc_worker.server import Server


class FakeEngine:
    def __init__(self, behaviour="ok"):
        self.behaviour = behaviour
        self.started = threading.Event()
        self.release = threading.Event()

    def separate(self, input_path, output_dir, model_id, emit, token):
        emit({"type": "status", "stage": "separating"})
        if self.behaviour == "error":
            raise EngineError("separation_failed", "boom")
        if self.behaviour == "block":
            self.started.set()
            while not token.cancelled:
                self.release.wait(0.01)
            raise JobCancelled()
        return {"vocals": output_dir + "/vocals.wav"}


def make(engine=None, tmp_path=None):
    out = io.StringIO()
    server = Server(engine or FakeEngine(), model_dir=tmp_path, out=out)
    return server, out


def events(out):
    return [json.loads(line) for line in out.getvalue().splitlines()]


SEP = json.dumps({"type": "separate", "id": "j1", "input": "/a.wav",
                  "output_dir": "/o", "model": "zfturbo-vocals-v1"})


def test_hello_reports_protocol_version(tmp_path):
    server, out = make(tmp_path=tmp_path)
    server.handle_line(json.dumps({"type": "hello", "id": "h"}))
    ev = events(out)[0]
    assert ev["type"] == "hello" and ev["id"] == "h" and ev["protocol"] == 1


def test_list_models(tmp_path):
    server, out = make(tmp_path=tmp_path)
    server.handle_line(json.dumps({"type": "list_models", "id": "l"}))
    ev = events(out)[0]
    assert ev["type"] == "models"
    assert ev["models"][0]["id"] == "zfturbo-vocals-v1"


def test_malformed_line_produces_protocol_error_without_crash(tmp_path):
    server, out = make(tmp_path=tmp_path)
    server.handle_line("garbage")
    ev = events(out)[0]
    assert ev["type"] == "error" and ev["code"] == "protocol_error"


def test_separate_emits_events_tagged_with_job_id_then_result(tmp_path):
    server, out = make(tmp_path=tmp_path)
    server.handle_line(SEP)
    server.wait_idle()
    evs = events(out)
    assert all(e["id"] == "j1" for e in evs)
    assert evs[0]["type"] == "accepted"
    assert evs[-1] == {"type": "result", "id": "j1", "stems": {"vocals": "/o/vocals.wav"},
                       "elapsed_s": evs[-1]["elapsed_s"]}


def test_engine_error_is_reported(tmp_path):
    server, out = make(FakeEngine("error"), tmp_path)
    server.handle_line(SEP)
    server.wait_idle()
    last = events(out)[-1]
    assert last["type"] == "error" and last["code"] == "separation_failed" and last["id"] == "j1"


def test_cancel_running_job(tmp_path):
    engine = FakeEngine("block")
    server, out = make(engine, tmp_path)
    server.handle_line(SEP)
    assert engine.started.wait(2)
    server.handle_line(json.dumps({"type": "cancel", "id": "j1"}))
    server.wait_idle()
    assert events(out)[-1] == {"type": "cancelled", "id": "j1"}


def test_second_job_while_busy_is_rejected(tmp_path):
    engine = FakeEngine("block")
    server, out = make(engine, tmp_path)
    server.handle_line(SEP)
    assert engine.started.wait(2)
    server.handle_line(SEP.replace("j1", "j2"))
    busy = [e for e in events(out) if e["id"] == "j2"]
    assert busy == [{"type": "error", "id": "j2", "code": "busy",
                     "message": "Another separation job is running"}]
    server.handle_line(json.dumps({"type": "cancel", "id": "j1"}))
    server.wait_idle()


def test_shutdown_returns_false(tmp_path):
    server, _ = make(tmp_path=tmp_path)
    assert server.handle_line(json.dumps({"type": "shutdown", "id": "s"})) is False
    assert server.handle_line(json.dumps({"type": "hello", "id": "h"})) is True
