"""Adapter around mlx_audio_separator.Separator (verified against 0.1.20).

This is the only module that touches the third-party library, so a library
upgrade or replacement is contained here.
"""

from __future__ import annotations

import gc
import hashlib
import importlib
import logging
import os
from contextlib import contextmanager
from pathlib import Path
from tempfile import TemporaryDirectory
from typing import Callable

import numpy as np

from .catalog import BECRUILY, KIM, SW_STRIDE_SECONDS
from .progress import CancelToken, ProgressCallback, make_progress_class

# Module whose download loop iterates through ``tqdm`` (model weights).
DOWNLOAD_MODULES = ("mlx_audio_separator.core",)

# Modules whose inference loops iterate through ``tqdm``.
PROGRESS_MODULES = (
    "mlx_audio_separator.separator.architectures.mdxc_separator",
    "mlx_audio_separator.separator.architectures.mdx_separator",
    "mlx_audio_separator.separator.architectures.vr_separator",
    "mlx_audio_separator.demucs_mlx.separate",
)


def mlx_device_name() -> str:
    import mlx.core as mx
    return str(mx.default_device()).replace("Device(", "").replace(")", "").replace(", ", ":")


# The pinned library does not list the guitar model. Resolve both Studio
# specialists through the same MDXC hook, including converted-only caches.
_KIM_BASE = "https://github.com/nomadkaraoke/python-audio-separator/releases/download/model-configs/"
_GUITAR_BASE = ("https://huggingface.co/becruily/mel-band-roformer-guitar/resolve/"
                "e9624f565871f933ac48b7b2af3fbadf763bf438/")
_SPECIALISTS = {
    KIM.filename: (
        KIM.display_name,
        (_KIM_BASE + KIM.filename, "87201f4d31afb5bc79993230fc49446918425574db48c01c405e44f365c7559e"),
        (_KIM_BASE + "vocals_mel_band_roformer.yaml", "b958b29c8f7195f0d86bee6759a33980db675c4ecaf2fcaa80fa125828e6cd38"),
    ),
    BECRUILY.filename: (
        BECRUILY.display_name,
        (_GUITAR_BASE + BECRUILY.filename, "83472bbf125774af5282d2e0b86df89eaf2dd45e8a4ec8d68e820ebf3e42a83c"),
        (_GUITAR_BASE + "config_guitar_becruily.yaml", "b681c3f886251b04b666b3f06e87ce65d7ec610e40b5d75915c01782e5444b0e"),
    ),
}


def studio_model_files(model_dir: Path, filename: str, download: Callable[[str, str], None]):
    """Return the five fields expected by Separator.load_model in 0.1.20."""
    name, checkpoint, config = _SPECIALISTS[filename]
    weights = model_dir / filename
    converted = weights.with_suffix(".safetensors")
    yaml = weights.with_suffix(".yaml")

    def fetch(path: Path, source: tuple[str, str]) -> None:
        if path.is_file():
            return
        url, digest = source
        with TemporaryDirectory(dir=model_dir) as folder:
            temp = Path(folder) / path.name
            download(url, str(temp))
            with temp.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                    raise ValueError(f"SHA-256 mismatch for {path.name}")
            temp.replace(path)

    if converted.is_file():
        weights = converted
    else:
        fetch(weights, checkpoint)
    fetch(yaml, config)
    return filename, "MDXC", name, str(weights), str(yaml)


class MLXBackend:
    def __init__(self, model_dir: Path) -> None:
        self.model_dir = Path(model_dir)
        self.model_dir.mkdir(parents=True, exist_ok=True)
        self._separator = None
        # Demucs conversions default to ~/.cache; keep them with the other
        # models, and never adopt weights from caches outside the model dir.
        os.environ["MLX_AUDIO_SEPARATOR_DEMUCS_CACHE_DIR"] = str(self.model_dir / "demucs-mlx")
        os.environ["MLX_AUDIO_SEPARATOR_NO_LEGACY_CACHE"] = "1"

    def load(self, filename: str, on_progress: ProgressCallback, token: CancelToken) -> None:
        from mlx_audio_separator import Separator

        # In MLX 0.1.20 MDXC "overlap" is the stride in seconds. SW uses
        # 9.29 s windows, so a 3.1 s stride blends about three predictions.
        options = {"mdxc_params": {"overlap": SW_STRIDE_SECONDS}} if filename == "BS-Roformer-SW.ckpt" else {}
        if filename in _SPECIALISTS:
            options = {"mdxc_params": {"overlap": 3.6}}
        sep = Separator(
            **options,
            log_level=logging.WARNING,
            model_file_dir=str(self.model_dir),
            output_dir=str(self.model_dir),  # replaced per job
            output_format="WAV",
            # 1.0 = only attenuate a stem that would clip; keeps the relative
            # balance between stems identical to the original mix.
            normalization_threshold=1.0,
            # Keep the MLX conversion of PyTorch checkpoints so later loads
            # need neither the conversion time nor torch.
            save_converted_safetensors=True,
        )
        sep._set_strict_separation_errors(True)
        with _patched_progress(DOWNLOAD_MODULES, make_progress_class(on_progress, token)):
            if filename in _SPECIALISTS:
                # Override only this instance, and release the closure after loading.
                sep.download_model_files = lambda key: studio_model_files(
                    self.model_dir, key, sep.download_file_if_not_exists)
                try:
                    sep.load_model(filename)
                finally:
                    del sep.download_model_files
            else:
                sep.load_model(filename)
        self._separator = sep

    def unload(self) -> None:
        self._separator = None
        gc.collect()
        try:
            import mlx.core as mx
            mx.clear_cache()
        except Exception:
            pass

    @staticmethod
    def decode_mix(path: str) -> np.ndarray:
        """Use the separator's decoder and clock for all Studio passes."""
        import mlx_audio_io as audio

        signal, _ = audio.load(path, sr=44100, dtype="float32", layout="channels_first")
        channels = np.atleast_2d(np.asarray(signal))
        if channels.shape[0] == 1:
            channels = np.repeat(channels, 2, axis=0)
        if channels.shape[0] != 2:
            raise ValueError("Studio Quality requires mono or stereo input")
        return channels.T.flatten()

    def separate(self, input_path: str, output_dir: str, names: dict[str, str],
                 on_progress: ProgressCallback, token: CancelToken) -> None:
        sep = self._separator
        if sep is None:
            raise RuntimeError("No model loaded")
        sep.output_dir = output_dir
        sep.model_instance.output_dir = output_dir

        with _patched_progress(PROGRESS_MODULES, make_progress_class(on_progress, token)):
            sep.separate(input_path, custom_output_names=names)


@contextmanager
def _patched_progress(module_names: tuple[str, ...], progress_cls: type):
    """Temporarily route the library's tqdm loops through our reporter."""
    patched: list[tuple[object, object]] = []
    for name in module_names:
        try:
            module = importlib.import_module(name)
        except ImportError:
            continue
        if hasattr(module, "tqdm"):
            patched.append((module, module.tqdm))
            module.tqdm = progress_cls
    try:
        yield
    finally:
        for module, original in patched:
            module.tqdm = original
