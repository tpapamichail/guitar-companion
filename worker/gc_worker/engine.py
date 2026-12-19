"""Separation job orchestration, independent of the ML library."""

from __future__ import annotations

import shutil
from pathlib import Path
from typing import Any, Callable, Protocol

import numpy as np

from .catalog import ModelSpec, converter_available, find_model, is_available, is_installed
from .progress import CancelToken, JobCancelled, ProgressCallback
from .stem_mix import mix_wavs
from .studio import separate_studio

Emit = Callable[[dict[str, Any]], None]


class EngineError(Exception):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code


class Backend(Protocol):
    """An ML library adapter (``<name>_backend.py``, built by ``backends.select``)."""

    name: str                       # catalog key: "mlx" | "torch"
    device: str                     # e.g. "gpu:0", "cpu", "cuda:0"
    capabilities: frozenset[str]    # e.g. {"transcription"}

    def decode_mix(self, path: str) -> np.ndarray: ...
    def load(self, filename: str, on_progress: ProgressCallback, token: CancelToken) -> None: ...
    def unload(self) -> None: ...
    def separate(self, input_path: str, output_dir: str, names: dict[str, str],
                 on_progress: ProgressCallback, token: CancelToken) -> None: ...


class SeparationEngine:
    """Holds at most one loaded model at a time to bound unified-memory use."""

    def __init__(self, model_dir: Path, backend: Backend, output_ext: str = "wav",
                 converter_available: bool | None = None) -> None:
        self.model_dir = Path(model_dir)
        self.backend = backend
        self.output_ext = output_ext
        self.has_converter = globals()["converter_available"]() if converter_available is None else converter_available
        self._loaded: str | None = None

    def transcribe(self, input_path: str, language: str, token: CancelToken) -> list[dict]:
        token.check()
        if not Path(input_path).is_file():
            raise EngineError("input_not_found", "Vocals file not found")
        if self._loaded is not None:
            self.backend.unload()
            self._loaded = None
        try:
            backend_transcribe = getattr(self.backend, "transcribe", None)
            if backend_transcribe is not None:
                return backend_transcribe(input_path, language, token)
            from .transcription import transcribe  # MLX (mlx-audio)
            return transcribe(self.model_dir, input_path, language, token)
        except JobCancelled:
            raise
        except Exception as exc:
            raise EngineError("transcription_failed", str(exc)) from exc

    def separate(self, input_path: str, output_dir: str, model_id: str,
                 emit: Emit, token: CancelToken) -> dict[str, str]:
        spec = find_model(model_id, self.backend.name)
        if spec is None:
            raise EngineError("unknown_model", f"Unknown model: {model_id}")
        if not is_available(spec, self.model_dir, self.has_converter):
            raise EngineError("converter_missing",
                              f"{spec.display_name} must be converted on first use; "
                              "install the worker's 'convert' extra (scripts/setup-worker.sh --with-converter)")
        if not Path(input_path).is_file():
            raise EngineError("input_not_found", f"Input file not found: {input_path}")
        out = Path(output_dir)
        if out.exists():
            raise EngineError("output_exists", f"Output directory already exists: {output_dir}")

        token.check()
        out.mkdir(parents=True)
        try:
            if spec.passes:
                self._studio(spec, input_path, out, emit, token)
            else:
                self._ensure_loaded(spec, emit, token)
                token.check()
                emit({"type": "status", "stage": "separating"})
                names = {stem: stem for stem in spec.model_stems}
                self.backend.separate(input_path, str(out), names, self._progress(emit, "separating"), token)
            token.check()
            emit({"type": "status", "stage": "finalizing"})
            self._apply_mixdowns(spec, out)
            result = {stem: str(out / f"{stem}.{self.output_ext}") for stem in spec.stems}
            missing = [p for p in result.values() if not Path(p).is_file()]
            if missing:
                raise EngineError("separation_failed", f"Missing stem output: {missing}")
            token.check()
            return result
        except (JobCancelled, EngineError):
            shutil.rmtree(out, ignore_errors=True)
            raise
        except Exception as exc:
            shutil.rmtree(out, ignore_errors=True)
            raise EngineError("separation_failed", str(exc)) from exc

    def _studio(self, spec: ModelSpec, input_path: str, out: Path, emit: Emit, token: CancelToken) -> None:
        progress = self._progress(emit, "separating")
        count = len(spec.passes) + 1  # second, shifted SW pass
        index = 0

        def run(model: ModelSpec, source: Path, folder: Path) -> None:
            nonlocal index
            token.check()
            self._ensure_loaded(model, emit, token)
            token.check()
            emit({"type": "status", "stage": "separating"})
            progress(index, count)
            highest = 0.0

            def update(done: int, total: int) -> None:
                # A Demucs bag can restart the chunk counter for each model.
                nonlocal highest
                token.check()
                if total > 0 and done / total > highest:
                    highest = min(done / total, 1)
                    progress(index + highest, count)

            folder.mkdir()
            names = {stem: stem for stem in model.model_stems}
            self.backend.separate(str(source), str(folder), names, update, token)
            token.check()
            index += 1
            progress(index, count)

        separate_studio(spec, self.backend.decode_mix(input_path), out, run, token)

    def _apply_mixdowns(self, spec: ModelSpec, out: Path) -> None:
        if not spec.mixdowns:
            return
        path = lambda stem: out / f"{stem}.{self.output_ext}"
        for target, sources in spec.mixdowns:
            mix_wavs([path(s) for s in sources], path(target))
        for stem in spec.model_stems:
            if stem not in spec.stems:
                path(stem).unlink(missing_ok=True)

    @staticmethod
    def _progress(emit: Emit, stage: str) -> ProgressCallback:
        def on_progress(done: int, total: int) -> None:
            if total > 0:
                emit({"type": "progress", "stage": stage,
                      "fraction": round(min(done / total, 1.0), 4)})
        return on_progress

    def _ensure_loaded(self, spec: ModelSpec, emit: Emit, token: CancelToken) -> None:
        if self._loaded == spec.filename:
            return
        if self._loaded is not None:
            self.backend.unload()
            self._loaded = None
        stage = "loading_model" if is_installed(spec, self.model_dir) else "downloading_model"
        emit({"type": "status", "stage": stage})
        self.model_dir.mkdir(parents=True, exist_ok=True)
        before = set(self.model_dir.rglob("*"))
        try:
            self.backend.load(spec.filename, self._progress(emit, stage), token)
        except BaseException as exc:
            # A half-downloaded checkpoint would be mistaken for a complete one
            # next time; remove everything this attempt created.
            self._remove_new_files(before)
            if isinstance(exc, JobCancelled):
                raise
            raise EngineError("model_load_failed", str(exc)) from exc
        self._loaded = spec.filename

    def _remove_new_files(self, before: set[Path]) -> None:
        created = sorted(set(self.model_dir.rglob("*")) - before, key=lambda p: len(p.parts), reverse=True)
        for path in created:
            if path.is_dir():
                shutil.rmtree(path, ignore_errors=True)
            else:
                path.unlink(missing_ok=True)
