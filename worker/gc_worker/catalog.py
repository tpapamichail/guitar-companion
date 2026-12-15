"""Curated model catalog exposed to the app.

Only models verified end-to-end on the MLX backend are listed. Each entry
declares exactly which stems it produces, so the app never offers a
separation mode the model cannot deliver. Models shipped as PyTorch
checkpoints are converted once to MLX safetensors (needs the optional
``convert`` extra) and are reported unavailable when neither the converter
nor converted weights are present.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Any


@dataclass(frozen=True)
class ModelSpec:
    id: str
    filename: str          # identifier understood by mlx_audio_separator
    display_name: str
    architecture: str
    mode: str              # "vocals" | "band4" | "band6"
    stems: tuple[str, ...]  # lower-case canonical stem names, output order
    quality_tiers: tuple[str, ...]  # "fast" | "balanced" | "max"
    approx_download_mb: int
    license_note: str
    # Files (globs, relative to the model dir) that prove the model is usable.
    installed_globs: tuple[str, ...] = ()
    # True when first use converts a PyTorch checkpoint (needs the converter extra).
    requires_conversion: bool = False
    # Stems the model itself writes; defaults to ``stems``. Differs when
    # ``mixdowns`` combine some of them into one delivered stem.
    model_stems: tuple[str, ...] = ()
    # (delivered stem, model stems summed into it), applied after separation.
    mixdowns: tuple[tuple[str, tuple[str, ...]], ...] = ()

    def __post_init__(self) -> None:
        if not self.model_stems:
            object.__setattr__(self, "model_stems", self.stems)


CATALOG: tuple[ModelSpec, ...] = (
    ModelSpec(
        id="zfturbo-vocals-v1",
        filename="mel-roformer-zfturbo-vocals-v1-mlx",
        display_name="Mel-Band RoFormer Vocals (ZFTurbo v1)",
        architecture="MelBand-RoFormer",
        mode="vocals",
        stems=("vocals", "instrumental"),
        quality_tiers=("balanced",),
        approx_download_mb=68,
        license_note="Pre-converted MLX weights from mlx-community on Hugging Face",
        installed_globs=("mel-roformer-zfturbo-vocals-v1-mlx/*.safetensors",),
    ),
    ModelSpec(
        id="bs-roformer-sw-vocals",
        filename="BS-Roformer-SW.ckpt",
        display_name="BS-RoFormer SW (vocals / instrumental)",
        architecture="BS-RoFormer",
        mode="vocals",
        stems=("vocals", "instrumental"),
        quality_tiers=("max",),
        approx_download_mb=700,
        license_note="Checkpoint by jarredou via the UVR model repository; converted locally to MLX",
        installed_globs=("BS-Roformer-SW.safetensors",),
        requires_conversion=True,
        model_stems=("vocals", "drums", "bass", "guitar", "piano", "other"),
        mixdowns=(("instrumental", ("drums", "bass", "guitar", "piano", "other")),),
    ),
    ModelSpec(
        id="bs-roformer-sw",
        filename="BS-Roformer-SW.ckpt",
        display_name="BS-RoFormer SW (6 stems)",
        architecture="BS-RoFormer",
        mode="band6",
        stems=("vocals", "drums", "bass", "guitar", "piano", "other"),
        quality_tiers=("balanced",),
        approx_download_mb=700,
        license_note="Checkpoint by jarredou via the UVR model repository; converted locally to MLX",
        installed_globs=("BS-Roformer-SW.safetensors",),
        requires_conversion=True,
    ),
    ModelSpec(
        id="htdemucs",
        filename="htdemucs.yaml",
        display_name="HT-Demucs (4 stems)",
        architecture="HT-Demucs",
        mode="band4",
        stems=("vocals", "drums", "bass", "other"),
        quality_tiers=("fast",),
        approx_download_mb=84,
        license_note="Meta Demucs v4 weights (MIT); converted locally to MLX",
        installed_globs=("demucs-mlx/htdemucs.safetensors",),
        requires_conversion=True,
    ),
    ModelSpec(
        id="htdemucs-ft",
        filename="htdemucs_ft.yaml",
        display_name="HT-Demucs fine-tuned (4 stems)",
        architecture="HT-Demucs (bag of 4)",
        mode="band4",
        stems=("vocals", "drums", "bass", "other"),
        quality_tiers=("max",),
        approx_download_mb=336,
        license_note="Meta Demucs v4 weights (MIT); converted locally to MLX",
        installed_globs=("demucs-mlx/htdemucs_ft.safetensors",),
        requires_conversion=True,
    ),
)


def find_model(model_id: str) -> ModelSpec | None:
    return next((m for m in CATALOG if m.id == model_id), None)


def is_installed(spec: ModelSpec, model_dir: Path) -> bool:
    return all(any(Path(model_dir).glob(pattern)) for pattern in spec.installed_globs)


def converter_available() -> bool:
    import importlib.util
    return all(importlib.util.find_spec(name) is not None for name in ("torch", "demucs"))


def is_available(spec: ModelSpec, model_dir: Path, has_converter: bool) -> bool:
    return not spec.requires_conversion or has_converter or is_installed(spec, model_dir)


def model_entries(model_dir: Path, converter_available: bool | None = None) -> list[dict[str, Any]]:
    has_converter = globals()["converter_available"]() if converter_available is None else converter_available
    return [
        {
            "id": m.id,
            "display_name": m.display_name,
            "architecture": m.architecture,
            "mode": m.mode,
            "stems": list(m.stems),
            "quality_tiers": list(m.quality_tiers),
            "approx_download_mb": m.approx_download_mb,
            "license_note": m.license_note,
            "installed": is_installed(m, model_dir),
            "requires_conversion": m.requires_conversion,
            "available": is_available(m, model_dir, has_converter),
        }
        for m in CATALOG
    ]
