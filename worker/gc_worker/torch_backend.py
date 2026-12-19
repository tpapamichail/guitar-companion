"""Adapter around python-audio-separator on PyTorch (verified against 0.49.1).

This is the only module that imports ``audio_separator`` or ``torch``, so a
library upgrade is contained here. Both are imported lazily (in ``probe``,
``load`` and friends), so importing this module needs neither.

The backend decodes the input and writes the stems itself and uses the
library only for inference (``Separator.separate_numpy``): outputs are
stereo 44.1 kHz 32-bit float WAVs whatever the input format, and FFmpeg is
needed only for inputs libsndfile cannot decode (e.g. M4A).
"""

from __future__ import annotations

import gc
import importlib
import logging
import os
import types
from contextlib import contextmanager
from pathlib import Path
from typing import Iterator

import numpy as np

from .backends import BackendStatus
from .catalog import KIM
from .progress import CancelToken, ProgressCallback, make_progress_class
from .stem_mix import IEEE_FLOAT, WavFormat, write_wav

NAME = "torch"
RATE = 44100
_FORMAT = WavFormat(IEEE_FLOAT, 2, RATE, 32)

# Module whose download loop calls ``tqdm(total=…).update`` (model weights).
DOWNLOAD_MODULES = ("audio_separator.separator.separator",)
# Modules whose inference loops iterate ``tqdm(...)`` imported by name.
PROGRESS_MODULES = (
    "audio_separator.separator.architectures.mdxc_separator",
    "audio_separator.separator.architectures.mdx_separator",
    "audio_separator.separator.architectures.vr_separator",
)
# Demucs imports the tqdm *module* and calls ``tqdm.tqdm(...)`` per chunk.
DEMUCS_PROGRESS_MODULES = ("audio_separator.separator.uvr_lib_v5.demucs.apply",)

# MDXC "overlap" in audio-separator is the number of windows per chunk
# (MLX uses a stride in seconds). SW has 13.35 s chunks: 4 gives a 3.3 s
# stride, close to the MLX 3.1 s. Kim has 8 s chunks: 2 gives 4 s (MLX 3.6 s).
MDXC_OVERLAP = {"BS-Roformer-SW.ckpt": 4, KIM.filename: 2}
# Upstream Demucs default, as on MLX; each extra shift is another full pass.
DEMUCS_SHIFTS = 1


def resolve_device(requested: str, cuda_available: bool, cuda_count: int) -> tuple[str, tuple[str, ...]]:
    """Returns (selected device, usable devices). MPS is not used."""
    cuda = tuple(f"cuda:{i}" for i in range(cuda_count)) if cuda_available else ()
    devices = cuda + ("cpu",)
    if requested == "cuda" and not cuda:
        raise ValueError("CUDA was requested but this PyTorch build has no usable CUDA device "
                         "(install GPU support, see docs/WORKER_PROTOCOL.md)")
    if requested == "cpu" or not cuda:
        return "cpu", devices
    return cuda[0], devices


def separator_version() -> str:
    from importlib.metadata import version
    return version("audio-separator")


def _transcription_available() -> bool:
    """Whisper transcription (``whisper_transcription.py``) needs transformers and the hub client."""
    try:
        import importlib.util
        return all(importlib.util.find_spec(name) is not None for name in ("transformers", "huggingface_hub"))
    except (ImportError, ValueError):
        return False


def probe(device: str) -> BackendStatus:
    try:
        import torch
        import audio_separator.separator  # noqa: F401
        version = separator_version()
    except Exception as exc:  # reported in hello; the app shows diagnostics
        return BackendStatus.unavailable(NAME, repr(exc))
    try:
        selected, devices = resolve_device(device, torch.cuda.is_available(), torch.cuda.device_count())
    except ValueError as exc:
        return BackendStatus.unavailable(NAME, str(exc))
    return BackendStatus(
        name=NAME, available=True, device=selected, devices=devices,
        capabilities=frozenset({"transcription"}) if _transcription_available() else frozenset(),
        separator_version=version,
    )


def create(model_dir: Path, status: BackendStatus) -> TorchBackend:
    return TorchBackend(model_dir, device=status.device, capabilities=status.capabilities)


def load_audio(path: str) -> np.ndarray:
    """Decodes like the library does (librosa: libsndfile, then audioread/FFmpeg)."""
    import librosa
    audio, _ = librosa.load(path, sr=RATE, mono=False, dtype=np.float32)
    return audio


def _stereo(path: str) -> np.ndarray:
    audio = np.asarray(load_audio(path), dtype=np.float32)
    if audio.ndim == 1:
        audio = np.stack([audio, audio])
    if audio.ndim != 2 or audio.shape[0] != 2:
        raise ValueError("The torch backend requires mono or stereo input")
    return audio


def _separator_class():
    from audio_separator.separator import Separator

    class OptionalFFmpegSeparator(Separator):
        """The library refuses to start without FFmpeg, which it needs only to write files."""

        def check_ffmpeg_installed(self):
            try:
                super().check_ffmpeg_installed()
            except FileNotFoundError:
                pass

    return OptionalFFmpegSeparator


class TorchBackend:
    name = NAME

    def __init__(self, model_dir: Path, device: str = "cpu",
                 capabilities: frozenset[str] = frozenset()) -> None:
        self.device = device
        self.capabilities = capabilities
        self.model_dir = Path(model_dir)
        self.model_dir.mkdir(parents=True, exist_ok=True)
        self._separator = None
        # The library prefers this variable over model_file_dir; models must
        # stay in the app's model folder.
        os.environ.pop("AUDIO_SEPARATOR_MODEL_DIR", None)

    def load(self, filename: str, on_progress: ProgressCallback, token: CancelToken) -> None:
        import torch

        sep = _separator_class()(
            log_level=logging.WARNING,
            model_file_dir=str(self.model_dir),
            output_dir=str(self.model_dir),  # never written: stems come back as arrays
            # 1.0 = only attenuate a stem that would clip; keeps the relative
            # balance between stems identical to the original mix.
            normalization_threshold=1.0,
            sample_rate=RATE,
            demucs_params={"segment_size": "Default", "shifts": DEMUCS_SHIFTS, "overlap": 0.25,
                           "segments_enabled": True},
            mdxc_params={"segment_size": 256, "override_model_segment_size": False, "batch_size": None,
                         "overlap": MDXC_OVERLAP.get(filename), "pitch_shift": 0},
        )
        # The library picks CUDA, then MPS, by itself; use the probed device.
        sep.torch_device = torch.device(self.device)
        sep.torch_device_mps = None
        try:
            with _patched_progress(on_progress, token, DOWNLOAD_MODULES, ()):
                sep.load_model(filename)
        except SystemExit as exc:  # RoFormer load failures call sys.exit(1)
            raise RuntimeError(f"audio-separator could not load {filename} (details in the worker log)") from exc
        self._separator = sep

    def unload(self) -> None:
        self._separator = None
        gc.collect()
        if self.device.startswith("cuda"):
            import torch
            torch.cuda.empty_cache()

    @staticmethod
    def decode_mix(path: str) -> np.ndarray:
        """Interleaved stereo float32 at 44.1 kHz, the clock of every Studio pass."""
        return _stereo(path).T.ravel()

    def separate(self, input_path: str, output_dir: str, names: dict[str, str],
                 on_progress: ProgressCallback, token: CancelToken) -> None:
        sep = self._separator
        if sep is None:
            raise RuntimeError("No model loaded")
        audio = _stereo(input_path)
        token.check()
        with _patched_progress(on_progress, token):
            stems = sep.separate_numpy(np.ascontiguousarray(audio.T), RATE)
        token.check()
        by_name = {str(stem).lower(): samples for stem, samples in stems.items()}
        missing = [stem for stem in names if stem not in by_name]
        if missing:
            raise RuntimeError(f"The model returned no {', '.join(missing)} stem")
        for stem, name in names.items():
            token.check()
            samples = np.ascontiguousarray(by_name[stem], dtype=np.float32)
            write_wav(Path(output_dir) / f"{name}.wav", _FORMAT, samples.ravel())


    def transcribe(self, input_path: str, language: str, token: CancelToken) -> list[dict]:
        from .whisper_transcription import transcribe
        return transcribe(self.model_dir, input_path, language, token, device=self.device)


@contextmanager
def _patched_progress(on_progress: ProgressCallback, token: CancelToken,
                      plain: tuple[str, ...] | None = None,
                      namespaced: tuple[str, ...] | None = None) -> Iterator[None]:
    """Temporarily route the library's tqdm loops through our reporter."""
    plain = PROGRESS_MODULES if plain is None else plain
    namespaced = DEMUCS_PROGRESS_MODULES if namespaced is None else namespaced
    progress_cls = make_progress_class(on_progress, token)
    patched: list[tuple[object, object]] = []
    for names, replacement in ((plain, progress_cls), (namespaced, types.SimpleNamespace(tqdm=progress_cls))):
        for name in names:
            try:
                module = importlib.import_module(name)
            except ImportError:
                continue
            if hasattr(module, "tqdm"):
                patched.append((module, module.tqdm))
                module.tqdm = replacement
    try:
        yield
    finally:
        for module, original in patched:
            module.tqdm = original
