import io
import json
import threading

from gc_worker.backends import BackendStatus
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


MLX = BackendStatus(name="mlx", available=True, device="gpu:0", devices=("gpu:0", "cpu:0"),
                    capabilities=frozenset({"transcription"}), separator_version="0.1.20")
TORCH = BackendStatus(name="torch", available=True, device="cpu", devices=("cpu",))


def make(engine=None, tmp_path=None, status=MLX):
    out = io.StringIO()
    server = Server(engine or FakeEngine(), model_dir=tmp_path, out=out, status=status)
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


def test_consecutive_jobs_run_on_the_same_thread(tmp_path):
    # MLX streams are thread-local: a model loaded by one job must be usable
    # by the next, so every job runs on one long-lived worker thread.
    class ThreadRecorder(FakeEngine):
        threads = []

        def separate(self, *args):
            self.threads.append(threading.current_thread())
            return super().separate(*args)

    engine = ThreadRecorder()
    server, out = make(engine, tmp_path)
    for rid in ("j1", "j2", "j3"):
        server.handle_line(SEP.replace("j1", rid))
        server.wait_idle()
    assert [e["type"] for e in events(out) if e["type"] == "result"] == ["result"] * 3
    assert len(engine.threads) == 3
    assert all(t is engine.threads[0] for t in engine.threads)
    assert engine.threads[0] is not threading.current_thread()


def test_worker_is_idle_by_the_time_it_reports_a_terminal_event(tmp_path):
    # A client starts the next job as soon as it reads a terminal event, so
    # the worker must already accept new jobs when it writes one.
    class Probe(io.StringIO):
        server = None
        idle_at_terminal = []

        def write(self, text):
            if json.loads(text)["type"] in ("result", "error", "cancelled"):
                self.idle_at_terminal.append(self.server.wait_idle(0))
            return super().write(text)

    for engine in (FakeEngine(), FakeEngine("error")):
        out = Probe()
        server = Server(engine, model_dir=tmp_path, out=out, status=MLX)
        out.server = server
        server.handle_line(SEP)
        assert server.wait_idle(2)
    assert Probe.idle_at_terminal == [True, True]


def test_hello_reports_backend_device_and_capabilities(tmp_path):
    server, out = make(tmp_path=tmp_path)
    server.handle_line(json.dumps({"type": "hello", "id": "h"}))
    assert events(out)[0] == {"type": "hello", "id": "h", "protocol": 1, "worker_version": "0.1.0",
                              "backend": "mlx", "device": "gpu:0", "devices": ["gpu:0", "cpu:0"],
                              "mlx_device": "gpu:0", "transcription": True, "separator_version": "0.1.20"}


def test_hello_reports_transcription_truthfully(tmp_path):
    server, out = make(tmp_path=tmp_path, status=TORCH)
    server.handle_line(json.dumps({"type": "hello", "id": "h"}))
    ev = events(out)[0]
    assert ev["backend"] == "torch" and ev["device"] == "cpu" and ev["devices"] == ["cpu"]
    assert ev["transcription"] is False and ev["mlx_device"] == "unavailable"


def test_hello_of_a_worker_without_backend_reports_why(tmp_path):
    status = BackendStatus.unavailable("torch", "torch: No module named 'torch'")
    server, out = make(tmp_path=tmp_path, status=status)
    server.handle_line(json.dumps({"type": "hello", "id": "h"}))
    ev = events(out)[0]
    assert ev["device"] == "unavailable" and ev["startup_error"] == "torch: No module named 'torch'"


def test_list_models_uses_the_backend_catalog(tmp_path):
    from gc_worker.catalog import CATALOGS
    server, out = make(tmp_path=tmp_path, status=TORCH)
    server.handle_line(json.dumps({"type": "list_models", "id": "l"}))
    assert [m["id"] for m in events(out)[0]["models"]] == [m.id for m in CATALOGS["torch"]]


def test_list_models_of_an_unavailable_backend_marks_every_model_unavailable(tmp_path):
    server, out = make(tmp_path=tmp_path, status=BackendStatus.unavailable("mlx", "missing"))
    server.handle_line(json.dumps({"type": "list_models", "id": "l"}))
    models = events(out)[0]["models"]
    assert models and not any(m["available"] for m in models)


def test_transcribe_is_refused_without_the_capability(tmp_path):
    class Engine(FakeEngine):
        def transcribe(self, *args):
            raise AssertionError("must not run")

    server, out = make(Engine(), tmp_path, status=TORCH)
    server.handle_line(json.dumps({"type": "transcribe", "id": "t", "input": "/v.wav", "language": "en"}))
    assert server.wait_idle(2)
    assert events(out) == [{"type": "error", "id": "t", "code": "transcription_unsupported",
                            "message": "The torch backend cannot transcribe"}]
