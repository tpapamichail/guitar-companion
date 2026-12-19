"""Separation backend selection.

A backend is an ML library adapter living in ``gc_worker/<name>_backend.py``.
Each such module is imported lazily, only when its backend is probed, so the
worker starts on every OS even when a library (MLX, PyTorch) is missing.

A backend module provides two functions:

* ``probe(device: str) -> BackendStatus`` checks that the library imports and
  resolves the requested device (``auto``, ``cpu`` or ``cuda``). It reports
  problems in the returned status instead of raising.
* ``create(model_dir: Path, status: BackendStatus) -> Backend`` builds the
  adapter (see ``engine.Backend``) on the device the probe selected.

When no candidate is available the worker still starts with an
``UnavailableBackend`` so it can answer ``hello`` and ``list_models``.
"""

from __future__ import annotations

import importlib
import platform
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Mapping

BACKENDS = ("mlx", "torch")
DEVICES = ("auto", "cpu", "cuda")
UNAVAILABLE = "unavailable"


@dataclass(frozen=True)
class BackendStatus:
    name: str
    available: bool
    device: str                       # selected device, e.g. "gpu:0", "cpu", "cuda:0"
    devices: tuple[str, ...] = ()     # devices this backend could use
    capabilities: frozenset[str] = frozenset()  # e.g. {"transcription"}
    separator_version: str | None = None
    error: str | None = None

    @classmethod
    def unavailable(cls, name: str, error: str) -> BackendStatus:
        return cls(name=name, available=False, device=UNAVAILABLE, error=error)

    def hello_fields(self) -> dict[str, Any]:
        fields: dict[str, Any] = {
            "backend": self.name,
            "device": self.device,
            "devices": list(self.devices),
            # Protocol v1 clients read the device from ``mlx_device``.
            "mlx_device": self.device if self.name == "mlx" and self.available else UNAVAILABLE,
            "transcription": "transcription" in self.capabilities,
        }
        if self.separator_version:
            fields["separator_version"] = self.separator_version
        if self.error:
            fields["startup_error"] = self.error
        return fields


class UnavailableBackend:
    """Stands in when no backend works; every job fails with the reason."""

    capabilities: frozenset[str] = frozenset()

    def __init__(self, status: BackendStatus) -> None:
        self.name = status.name
        self.device = status.device
        self._reason = f"The {status.name} backend is unavailable: {status.error}"

    def _fail(self, *_: Any) -> Any:
        raise RuntimeError(self._reason)

    load = separate = decode_mix = _fail

    def unload(self) -> None:
        pass


def preference(requested: str, system: str | None = None, machine: str | None = None) -> tuple[str, ...]:
    """Backends to try, best first. MLX needs Apple Silicon."""
    if requested in BACKENDS:
        return (requested,)
    if requested != "auto":
        raise ValueError(f"Unknown backend: {requested!r}")
    system = sys.platform if system is None else system
    machine = platform.machine() if machine is None else machine
    return ("mlx", "torch") if system == "darwin" and machine == "arm64" else ("torch",)


def _module(name: str) -> Any:
    return importlib.import_module(f"{__package__}.{name}_backend")


def probe(name: str, device: str, module: Any = None) -> BackendStatus:
    try:
        module = _module(name) if module is None else module
    except Exception as exc:
        return BackendStatus.unavailable(name, f"{name} backend not installed: {exc!r}")
    try:
        return module.probe(device)
    except Exception as exc:
        return BackendStatus.unavailable(name, repr(exc))


def select(requested: str, device: str, model_dir: Path, *, order: tuple[str, ...] | None = None,
           modules: Mapping[str, Any] | None = None) -> tuple[BackendStatus, Any]:
    """Returns the first available backend's status and adapter."""
    if device not in DEVICES:
        raise ValueError(f"Unknown device: {device!r}")
    order = preference(requested) if order is None else order
    modules = modules or {}
    tried: list[BackendStatus] = []
    for name in order:
        status = probe(name, device, modules.get(name))
        if status.available:
            module = modules.get(name) or _module(name)
            return status, module.create(Path(model_dir), status)
        tried.append(status)
    reason = "; ".join(f"{s.name}: {s.error}" for s in tried)
    status = BackendStatus.unavailable(tried[0].name, reason)
    return status, UnavailableBackend(status)
