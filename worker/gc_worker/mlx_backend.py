"""Adapter around mlx_audio_separator.Separator (verified against 0.1.20).

This is the only module that touches the third-party library, so a library
upgrade or replacement is contained here.
"""

from __future__ import annotations

import gc
import importlib
import logging
import os
from contextlib import contextmanager
from pathlib import Path

from .progress import CancelToken, ProgressCallback, make_progress_class

# Modules whose inference loops iterate through ``tqdm``.
# Module whose download loop iterates through ``tqdm`` (model weights).
DOWNLOAD_MODULES = ("mlx_audio_separator.core",)

PROGRESS_MODULES = (
    "mlx_audio_separator.separator.architectures.mdxc_separator",
    "mlx_audio_separator.separator.architectures.mdx_separator",
    "mlx_audio_separator.separator.architectures.vr_separator",
    "mlx_audio_separator.demucs_mlx.separate",
)


def mlx_device_name() -> str:
    import mlx.core as mx
    return str(mx.default_device()).replace("Device(", "").replace(")", "").replace(", ", ":")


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
        options = {"mdxc_params": {"overlap": 3.1}} if filename == "BS-Roformer-SW.ckpt" else {}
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
