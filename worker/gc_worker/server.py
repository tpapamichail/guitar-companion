"""Request dispatch: one control loop and one long-lived separation thread.

MLX streams are thread-local, so a model loaded by one job is only usable
on the thread that loaded it: every job runs on the same worker thread.
"""

from __future__ import annotations

import queue
import threading
import time
from pathlib import Path
from typing import Any, TextIO

from . import PROTOCOL_VERSION, __version__
from .backends import BackendStatus
from .catalog import model_entries
from .engine import EngineError
from .progress import CancelToken, JobCancelled
from .protocol import ProtocolError, decode_request, encode_event


class Server:
    def __init__(self, engine: Any, model_dir: Path, out: TextIO, *, status: BackendStatus) -> None:
        self.engine = engine
        self.model_dir = Path(model_dir)
        self.out = out
        self.status = status
        self._write_lock = threading.Lock()
        self._jobs: queue.Queue[tuple[dict[str, Any], CancelToken]] = queue.Queue()
        self._thread: threading.Thread | None = None
        self._idle = threading.Event()
        self._idle.set()
        self._job_id: str | None = None
        self._token: CancelToken | None = None

    # -- output -----------------------------------------------------------
    def emit(self, event: dict[str, Any]) -> None:
        with self._write_lock:
            self.out.write(encode_event(event))
            self.out.flush()

    # -- input ------------------------------------------------------------
    def handle_line(self, line: str) -> bool:
        """Handle one request line. Returns False when the worker should exit."""
        if not line.strip():
            return True
        try:
            req = decode_request(line)
        except ProtocolError as exc:
            self.emit({"type": "error", "id": None, "code": "protocol_error", "message": str(exc)})
            return True

        kind, rid = req["type"], req["id"]
        if kind == "hello":
            self.emit({"type": "hello", "id": rid, "protocol": PROTOCOL_VERSION,
                       "worker_version": __version__, **self.status.hello_fields()})
        elif kind == "list_models":
            self.emit({"type": "models", "id": rid,
                       "models": model_entries(self.model_dir, backend=self.status.name,
                                               backend_available=self.status.available)})
        elif kind == "transcribe" and "transcription" not in self.status.capabilities:
            self.emit({"type": "error", "id": rid, "code": "transcription_unsupported",
                       "message": f"The {self.status.name} backend cannot transcribe"})
        elif kind in ("separate", "transcribe"):
            self._start_job(req)
        elif kind == "cancel":
            if self._job_id == rid and self._token is not None:
                self._token.cancel()
        elif kind == "shutdown":
            if self._token is not None:
                self._token.cancel()
            self.wait_idle()
            return False
        return True

    def wait_idle(self, timeout: float | None = None) -> bool:
        """Waits for the running job to finish; True when the worker is idle."""
        return self._idle.wait(timeout)

    # -- jobs -------------------------------------------------------------
    def _start_job(self, req: dict[str, Any]) -> None:
        rid = req["id"]
        if not self._idle.is_set():
            self.emit({"type": "error", "id": rid, "code": "busy",
                       "message": "Another separation job is running"})
            return
        self._job_id = rid
        self._token = CancelToken()
        self.emit({"type": "accepted", "id": rid})
        self._idle.clear()
        if self._thread is None:
            self._thread = threading.Thread(target=self._job_loop, name="separation", daemon=True)
            self._thread.start()
        self._jobs.put((req, self._token))

    def _job_loop(self) -> None:
        while True:
            req, token = self._jobs.get()
            terminal = self._run_job(req, token)
            # Idle before the client hears the outcome: it may start the
            # next job as soon as it reads the terminal event.
            self._job_id = None
            self._idle.set()
            self.emit(terminal)

    def _run_job(self, req: dict[str, Any], token: CancelToken) -> dict[str, Any]:
        """Runs one job and returns its terminal event (never raises)."""
        rid = req["id"]
        started = time.monotonic()

        def emit(event: dict[str, Any]) -> None:
            self.emit({**event, "id": rid})

        try:
            if req["type"] == "transcribe":
                words = self.engine.transcribe(req["input"], req["language"], token)
                return {"type": "transcription", "id": rid, "words": words}
            stems = self.engine.separate(req["input"], req["output_dir"], req["model"], emit, token)
            return {"type": "result", "id": rid, "stems": stems,
                    "elapsed_s": round(time.monotonic() - started, 3)}
        except JobCancelled:
            return {"type": "cancelled", "id": rid}
        except EngineError as exc:
            return {"type": "error", "id": rid, "code": exc.code, "message": str(exc)}
        except Exception as exc:  # never let the worker die silently
            return {"type": "error", "id": rid, "code": "internal_error", "message": repr(exc)}
