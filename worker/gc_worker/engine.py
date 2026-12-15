"""Separation job orchestration, independent of the ML library."""

from __future__ import annotations

import shutil
from pathlib import Path
from typing import Any, Callable, Protocol

from .catalog import ModelSpec, find_model, is_installed
from .progress import CancelToken, JobCancelled, ProgressCallback

Emit = Callable[[dict[str, Any]], None]


class EngineError(Exception):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code


class Backend(Protocol):
    def load(self, filename: str) -> None: ...
    def unload(self) -> None: ...
    def separate(self, input_path: str, output_dir: str, names: dict[str, str],
                 on_progress: ProgressCallback, token: CancelToken) -> None: ...


class SeparationEngine:
    """Holds at most one loaded model at a time to bound unified-memory use."""

    def __init__(self, model_dir: Path, backend: Backend, output_ext: str = "wav") -> None:
        self.model_dir = Path(model_dir)
        self.backend = backend
        self.output_ext = output_ext
        self._loaded: str | None = None

    def separate(self, input_path: str, output_dir: str, model_id: str,
                 emit: Emit, token: CancelToken) -> dict[str, str]:
        spec = find_model(model_id)
        if spec is None:
            raise EngineError("unknown_model", f"Unknown model: {model_id}")
        if not Path(input_path).is_file():
            raise EngineError("input_not_found", f"Input file not found: {input_path}")
        out = Path(output_dir)
        if out.exists():
            raise EngineError("output_exists", f"Output directory already exists: {output_dir}")

        self._ensure_loaded(spec, emit)
        token.check()

        emit({"type": "status", "stage": "separating"})

        def on_progress(done: int, total: int) -> None:
            if total > 0:
                emit({"type": "progress", "stage": "separating",
                      "fraction": round(min(done / total, 1.0), 4)})

        names = {stem: stem for stem in spec.stems}
        out.mkdir(parents=True)
        try:
            self.backend.separate(input_path, str(out), names, on_progress, token)
        except JobCancelled:
            shutil.rmtree(out, ignore_errors=True)
            raise
        except Exception as exc:  # library failures surface as structured errors
            shutil.rmtree(out, ignore_errors=True)
            raise EngineError("separation_failed", str(exc)) from exc

        emit({"type": "status", "stage": "finalizing"})
        result = {stem: str(out / f"{stem}.{self.output_ext}") for stem in spec.stems}
        missing = [p for p in result.values() if not Path(p).is_file()]
        if missing:
            shutil.rmtree(out, ignore_errors=True)
            raise EngineError("separation_failed", f"Missing stem output: {missing}")
        return result

    def _ensure_loaded(self, spec: ModelSpec, emit: Emit) -> None:
        if self._loaded == spec.filename:
            return
        if self._loaded is not None:
            self.backend.unload()
            self._loaded = None
        stage = "loading_model" if is_installed(spec, self.model_dir) else "downloading_model"
        emit({"type": "status", "stage": stage})
        try:
            self.backend.load(spec.filename)
        except Exception as exc:
            raise EngineError("model_load_failed", str(exc)) from exc
        self._loaded = spec.filename
