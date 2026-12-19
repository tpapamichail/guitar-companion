"""Curated model catalog exposed to the app.

The public catalog contains individual models and multi-pass recipes. Each entry
declares exactly which stems it produces, so the app never offers a
separation mode the model cannot deliver. Models shipped as PyTorch
checkpoints are converted once to MLX safetensors (needs the optional
``convert`` extra) and are reported unavailable when neither the converter
nor converted weights are present.

Each backend has its own catalog (``CATALOGS``). An id shared between
backends always produces the same stems, so a stored ``modelID`` keeps its
meaning whichever backend ran it. Only MLX models need conversion.
"""

from __future__ import annotations

from dataclasses import dataclass, replace
from pathlib import Path
from typing import Any


SW_STRIDE_SECONDS = 3.1


@dataclass(frozen=True)
class ModelSpec:
    id: str
    filename: str          # identifier understood by the backend's separator library
    display_name: str
    architecture: str
    mode: str              # "vocals" | "band4" | "band6"
    stems: tuple[str, ...]  # lower-case canonical stem names, output order
    quality_tiers: tuple[str, ...]  # "fast" | "balanced" | "max" | "studio"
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

    # Studio recipes run these models sequentially. Internal specialists are
    # never advertised as standalone jobs.
    passes: tuple[ModelSpec, ...] = ()

    def __post_init__(self) -> None:
        if not self.model_stems:
            object.__setattr__(self, "model_stems", self.stems)


_SINGLE_MODELS: tuple[ModelSpec, ...] = (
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


KIM = ModelSpec(
    id="kim", filename="vocals_mel_band_roformer.ckpt",
    display_name="Kimberley Jensen Vocals", architecture="MelBand-RoFormer",
    mode="vocals", stems=("vocals", "other"), quality_tiers=(),
    approx_download_mb=914, license_note="Kimberley Jensen vocals weights via python-audio-separator",
    installed_globs=("vocals_mel_band_roformer.safetensors", "vocals_mel_band_roformer.yaml"),
    requires_conversion=True,
)
BECRUILY = ModelSpec(
    id="becruily", filename="becruily_guitar.ckpt",
    display_name="Becruily Guitar", architecture="MelBand-RoFormer",
    mode="band6", stems=("guitar", "other"), quality_tiers=(),
    approx_download_mb=46, license_note="Becruily guitar weights via Hugging Face",
    installed_globs=("becruily_guitar.safetensors", "becruily_guitar.yaml"),
    requires_conversion=True,
)


def _studio(mode: str) -> ModelSpec:
    sw = next(m for m in _SINGLE_MODELS if m.id == "bs-roformer-sw")
    ft = next(m for m in _SINGLE_MODELS if m.id == "htdemucs-ft")
    passes = (sw, KIM)
    stems = ("vocals", "instrumental")
    if mode != "vocals":
        passes += (ft,)
        stems = ft.stems
    if mode == "band6":
        passes += (BECRUILY,)
        stems = sw.stems
    return ModelSpec(
        id=f"studio-{mode}", filename="", mode=mode, stems=stems, quality_tiers=("studio",),
        display_name=f"Studio Quality ({len(stems)} stems)", architecture="Ensemble",
        approx_download_mb=sum(m.approx_download_mb for m in passes),
        license_note=" · ".join(m.license_note for m in passes),
        installed_globs=tuple(pattern for m in passes for pattern in m.installed_globs),
        requires_conversion=True, passes=passes,
    )


CATALOG = _SINGLE_MODELS + tuple(_studio(mode) for mode in ("vocals", "band4", "band6"))


def _torch_twin(model_id: str, installed_globs: tuple[str, ...], license_note: str) -> ModelSpec:
    """A python-audio-separator model producing the same stems as the MLX entry."""
    twin = next(m for m in _SINGLE_MODELS if m.id == model_id)
    return replace(twin, installed_globs=installed_globs, requires_conversion=False,
                   license_note=license_note)


# Verified against audio-separator 0.49.1: ``filename`` is the identifier its
# ``Separator.load_model`` accepts and ``installed_globs`` are the files it
# downloads flat into the model dir (the same files the MLX backend keeps
# before conversion, so a shared model dir serves both backends).
# Not on torch: ZFTurbo vocals v1 (not in the library's model list) and the
# six-stem Studio recipe, because Becruily guitar fails to load in 0.49.1
# (its MelBand mask estimator ignores ``mlp_expansion_factor``).
_UVR = "Checkpoint by jarredou via the UVR model repository"
_DEMUCS = "Meta Demucs v4 weights (MIT)"
_FT_WEIGHTS = ("f7e0c4bc-ba3fe64a.th", "d12395a8-e57c48e6.th", "92cfc3b6-ef3bcb9c.th", "04573f0d-f3cf25b2.th")
_TORCH_SINGLE: tuple[ModelSpec, ...] = (
    _torch_twin("bs-roformer-sw-vocals", ("BS-Roformer-SW.ckpt", "BS-Roformer-SW.yaml"), _UVR),
    _torch_twin("bs-roformer-sw", ("BS-Roformer-SW.ckpt", "BS-Roformer-SW.yaml"), _UVR),
    _torch_twin("htdemucs", ("htdemucs.yaml", "955717e8-8726e21a.th"), _DEMUCS),
    _torch_twin("htdemucs-ft", ("htdemucs_ft.yaml",) + _FT_WEIGHTS, _DEMUCS),
)
TORCH_KIM = replace(KIM, installed_globs=("vocals_mel_band_roformer.ckpt", "vocals_mel_band_roformer.yaml"),
                    requires_conversion=False)


def _torch_studio(mode: str) -> ModelSpec:
    twins = {m.id: m for m in _TORCH_SINGLE} | {KIM.id: TORCH_KIM}
    spec = _studio(mode)
    passes = tuple(twins[p.id] for p in spec.passes)
    return replace(spec, passes=passes, requires_conversion=False,
                   license_note=" · ".join(m.license_note for m in passes),
                   installed_globs=tuple(pattern for m in passes for pattern in m.installed_globs))


TORCH_CATALOG: tuple[ModelSpec, ...] = _TORCH_SINGLE + tuple(_torch_studio(mode) for mode in ("vocals", "band4"))

CATALOGS: dict[str, tuple[ModelSpec, ...]] = {"mlx": CATALOG, "torch": TORCH_CATALOG}


def find_model(model_id: str, backend: str = "mlx") -> ModelSpec | None:
    return next((m for m in CATALOGS.get(backend, ()) if m.id == model_id), None)


def is_installed(spec: ModelSpec, model_dir: Path) -> bool:
    return all(any(Path(model_dir).glob(pattern)) for pattern in spec.installed_globs)


def converter_available() -> bool:
    import importlib.util
    return all(importlib.util.find_spec(name) is not None for name in ("torch", "demucs"))


def is_available(spec: ModelSpec, model_dir: Path, has_converter: bool) -> bool:
    return not spec.requires_conversion or has_converter or is_installed(spec, model_dir)


def model_entries(model_dir: Path, converter_available: bool | None = None, backend: str = "mlx",
                  backend_available: bool = True) -> list[dict[str, Any]]:
    has_converter = globals()["converter_available"]() if converter_available is None else converter_available
    return [
        {
            "id": m.id,
            "display_name": m.display_name,
            "architecture": m.architecture,
            "mode": m.mode,
            "stems": list(m.stems),
            "quality_tiers": list(m.quality_tiers),
            "approx_download_mb": (sum(p.approx_download_mb for p in m.passes if not is_installed(p, model_dir))
                                   if m.passes else m.approx_download_mb),
            "license_note": m.license_note,
            "installed": is_installed(m, model_dir),
            "requires_conversion": m.requires_conversion,
            "available": backend_available and is_available(m, model_dir, has_converter),
        }
        for m in CATALOGS[backend]
    ]
