"""Combine separated stems into one WAV (e.g. instrumental = all but vocals).

The separator writes WAVs in the source's sample format (16/24/32-bit PCM
or 32-bit float), so this reads and writes those itself; the stdlib
``wave`` module only understands integer PCM up to plain headers.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

import numpy as np

PCM, IEEE_FLOAT, EXTENSIBLE = 1, 3, 0xFFFE


@dataclass(frozen=True)
class WavFormat:
    tag: int        # PCM or IEEE_FLOAT
    channels: int
    rate: int
    bits: int

    @property
    def full_scale(self) -> float:
        return 1.0 if self.tag == IEEE_FLOAT else float(2 ** (self.bits - 1) - 1)


def mix_wavs(sources: Iterable[Path], target: Path) -> None:
    """Sums WAV files sample by sample into ``target``, in the sources' format.

    Like the separator's own normalization threshold of 1.0, the mix is
    attenuated only when the sum would clip, so its balance against the
    other stems is unchanged.
    """
    total: np.ndarray | None = None
    fmt: WavFormat | None = None
    for path in sources:
        this, samples = read_wav(Path(path))
        if fmt is not None and this != fmt:
            raise ValueError(f"Stem format mismatch in {Path(path).name}: {this} vs {fmt}")
        if total is None:
            total, fmt = samples, this
        elif samples.size != total.size:
            raise ValueError(f"Stem length mismatch in {Path(path).name}")
        else:
            total += samples
    if total is None or fmt is None:
        raise ValueError("No stems to mix")
    peak = float(np.abs(total).max(initial=0.0))
    if peak > fmt.full_scale:
        total *= fmt.full_scale / peak
    write_wav(Path(target), fmt, total)


def read_wav(path: Path) -> tuple[WavFormat, np.ndarray]:
    """Returns the format and the interleaved samples (in the format's own scale)."""
    raw = path.read_bytes()
    if raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError(f"{path.name} is not a WAV file")
    fmt: WavFormat | None = None
    pos = 12
    while pos + 8 <= len(raw):
        cid, size = raw[pos:pos + 4], struct.unpack("<I", raw[pos + 4:pos + 8])[0]
        body = raw[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            tag, channels, rate, _, _, bits = struct.unpack("<HHIIHH", body[:16])
            if tag == EXTENSIBLE:
                tag = struct.unpack("<H", body[24:26])[0]
            fmt = WavFormat(tag, channels, rate, bits)
        elif cid == b"data":
            if fmt is None:
                raise ValueError(f"{path.name}: data before fmt chunk")
            return fmt, _decode(body, fmt, path.name)
        pos += 8 + size + (size & 1)
    raise ValueError(f"{path.name} has no audio data")


def _decode(data: bytes, fmt: WavFormat, name: str) -> np.ndarray:
    if fmt.tag == IEEE_FLOAT and fmt.bits in (32, 64):
        return np.frombuffer(data, f"<f{fmt.bits // 8}").astype(np.float64)
    if fmt.tag == PCM and fmt.bits in (16, 32):
        return np.frombuffer(data, f"<i{fmt.bits // 8}").astype(np.float64)
    if fmt.tag == PCM and fmt.bits == 24:
        b = np.frombuffer(data[:len(data) - len(data) % 3], np.uint8).reshape(-1, 3).astype(np.int32)
        ints = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        return np.where(ints >= 1 << 23, ints - (1 << 24), ints).astype(np.float64)
    raise ValueError(f"Unsupported WAV sample format in {name}: tag {fmt.tag}, {fmt.bits}-bit")


def write_wav(path: Path, fmt: WavFormat, samples: np.ndarray) -> None:
    if fmt.tag == IEEE_FLOAT:
        data = samples.astype(f"<f{fmt.bits // 8}").tobytes()
    else:
        ints = np.round(samples).clip(-fmt.full_scale - 1, fmt.full_scale).astype(np.int64)
        if fmt.bits == 24:
            data = (ints.astype("<i4").view(np.uint8).reshape(-1, 4)[:, :3]).tobytes()
        else:
            data = ints.astype(f"<i{fmt.bits // 8}").tobytes()
    block = fmt.channels * fmt.bits // 8
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, fmt.tag, fmt.channels, fmt.rate,
                                   fmt.rate * block, block, fmt.bits)
    if fmt.tag == IEEE_FLOAT:
        chunks += b"fact" + struct.pack("<II", 4, len(samples) // max(fmt.channels, 1))
    chunks += b"data" + struct.pack("<I", len(data)) + data + (b"\x00" if len(data) & 1 else b"")
    path.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)
