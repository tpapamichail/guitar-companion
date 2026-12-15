"""Request dispatch: one control loop, at most one separation job thread."""

from __future__ import annotations

import threading
import time
from pathlib import Path
from typing import Any, TextIO

from . import PROTOCOL_VERSION, __version__
from .catalog import model_entries
from .engine import EngineError
from .progress import CancelToken, JobCancelled
from .protocol import ProtocolError, decode_request, encode_event


class Server:
    def __init__(self, engine: Any, model_dir: Path, out: TextIO, info: dict | None = None) -> None:
        self.engine = engine
        self.model_dir = Path(model_dir)
        self.out = out
        self.info = info or {}
        self._write_lock = threading.Lock()
        self._job: threading.Thread | None = None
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
                       "worker_version": __version__, **self.info})
        elif kind == "list_models":
            self.emit({"type": "models", "id": rid, "models": model_entries(self.model_dir)})
        elif kind == "separate":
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

    def wait_idle(self, timeout: float | None = None) -> None:
        job = self._job
        if job is not None:
            job.join(timeout)

    # -- jobs -------------------------------------------------------------
    def _start_job(self, req: dict[str, Any]) -> None:
        rid = req["id"]
        if self._job is not None and self._job.is_alive():
            self.emit({"type": "error", "id": rid, "code": "busy",
                       "message": "Another separation job is running"})
            return
        self._job_id = rid
        self._token = CancelToken()
        self.emit({"type": "accepted", "id": rid})
        self._job = threading.Thread(target=self._run_job, args=(req, self._token), daemon=True)
        self._job.start()

    def _run_job(self, req: dict[str, Any], token: CancelToken) -> None:
        rid = req["id"]
        started = time.monotonic()

        def emit(event: dict[str, Any]) -> None:
            self.emit({**event, "id": rid})

        try:
            stems = self.engine.separate(req["input"], req["output_dir"], req["model"], emit, token)
            self.emit({"type": "result", "id": rid, "stems": stems,
                       "elapsed_s": round(time.monotonic() - started, 3)})
        except JobCancelled:
            self.emit({"type": "cancelled", "id": rid})
        except EngineError as exc:
            self.emit({"type": "error", "id": rid, "code": exc.code, "message": str(exc)})
        except Exception as exc:  # never let the worker die silently
            self.emit({"type": "error", "id": rid, "code": "internal_error", "message": repr(exc)})
        finally:
            self._job_id = None
