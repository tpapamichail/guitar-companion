"""Curated model catalog exposed to the app.

Only models verified to run on the MLX backend without PyTorch conversion
are listed. Each entry declares exactly which stems it produces, so the app
never offers a separation mode the model cannot deliver.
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


CATALOG: tuple[ModelSpec, ...] = (
    ModelSpec(
        id="zfturbo-vocals-v1",
        filename="mel-roformer-zfturbo-vocals-v1-mlx",
        display_name="Mel-Band RoFormer Vocals (ZFTurbo v1)",
        architecture="MelBand-RoFormer",
        mode="vocals",
        stems=("vocals", "instrumental"),
        quality_tiers=("fast", "balanced", "max"),
        approx_download_mb=68,
        license_note="Pre-converted MLX weights from mlx-community on Hugging Face",
    ),
)


def find_model(model_id: str) -> ModelSpec | None:
    return next((m for m in CATALOG if m.id == model_id), None)


def is_installed(spec: ModelSpec, model_dir: Path) -> bool:
    path = Path(model_dir) / spec.filename
    return path.is_dir() and any(path.glob("*.safetensors"))


def model_entries(model_dir: Path) -> list[dict[str, Any]]:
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
        }
        for m in CATALOG
    ]
