"""Multi-pass separation and sample-aligned Studio reconstruction."""

from __future__ import annotations

from pathlib import Path
from tempfile import TemporaryDirectory
from typing import Callable

import numpy as np

from .catalog import SW_STRIDE_SECONDS, ModelSpec
from .progress import CancelToken
from .stem_mix import IEEE_FLOAT, WavFormat, read_wav, write_wav

_FORMAT = WavFormat(IEEE_FLOAT, 2, 44100, 32)
RunPass = Callable[[ModelSpec, Path, Path], None]


def ensemble(specialist: np.ndarray, reference: np.ndarray, token: CancelToken,
             *, specialist_weight: float = 0.75) -> np.ndarray:
    """Blend two stereo estimates, gently attenuating disputed frequency bins.

    The sine analysis/synthesis windows have unit summed squared gain at
    half overlap. A shared mask preserves stereo placement. Batch the FFTs
    so the temporary spectra stay small even for a long recording.
    """
    hop = 1024
    window = np.sin(np.pi * (np.arange(2 * hop) + 0.5) / (2 * hop)).astype(np.float32)
    frames = specialist.size // 2
    count = (frames + hop - 1) // hop + 1
    result = np.zeros(((count + 1) * hop, 2), dtype=np.float32)

    def spectrum(signal, start, stop):
        first, end = (start - 1) * hop, stop * hop
        block = signal.reshape(-1, 2)[max(0, first):end]
        padded = np.pad(block, ((max(0, -first), max(0, end - frames)), (0, 0)))
        windows = np.lib.stride_tricks.sliding_window_view(padded, 2 * hop, axis=0)[::hop]
        return np.fft.rfft(windows * window, axis=-1)

    for start in range(0, count, 64):
        token.check()
        stop = min(start + 64, count)
        a = spectrum(specialist, start, stop)
        b = spectrum(reference, start, stop)
        energy = (np.abs(a) ** 2 + np.abs(b) ** 2).sum(axis=1, keepdims=True)
        disagreement = (np.abs(a - b) ** 2).sum(axis=1, keepdims=True)
        mask = 1 - 0.125 * np.minimum(1, disagreement / (energy + 1e-12))
        estimate = specialist_weight * a + (1 - specialist_weight) * b
        blended = np.fft.irfft(estimate * mask, axis=-1) * window
        for offset, segment in enumerate(blended):
            pos = (start + offset) * hop
            result[pos:pos + 2 * hop] += segment.T
    return result[hop:hop + frames].ravel()


def separate_studio(spec: ModelSpec, mix: np.ndarray, out: Path, run: RunPass, token: CancelToken) -> None:
    """Use a common stereo clock, then return any residual to the backing."""
    if not mix.size or mix.size % 2 or not np.isfinite(mix).all():
        raise ValueError("Invalid Studio source audio")

    def predict(model: ModelSpec, source: Path, folder: Path, keep: set[str]) -> None:
        run(model, source, folder)
        # Each intermediate stereo file costs about 21 MB per minute.
        for unused in set(model.model_stems) - keep:
            (folder / f"{unused}.wav").unlink(missing_ok=True)

    def consume(folder: Path, stem: str, offset: int = 0) -> np.ndarray:
        token.check()
        path = folder / f"{stem}.wav"
        fmt, samples = read_wav(path)
        path.unlink()
        samples = samples[offset:]
        if fmt.rate != _FORMAT.rate or fmt.channels != 2 or samples.size != mix.size:
            raise ValueError(f"Studio stem alignment mismatch: {stem}")
        if not np.isfinite(samples).all():
            raise ValueError(f"Non-finite samples in {stem}")
        return samples.astype(np.float32) / fmt.full_scale

    def save(stem: str, samples: np.ndarray) -> None:
        token.check()
        write_wav(out / f"{stem}.wav", _FORMAT, samples)

    with TemporaryDirectory(dir=out) as folder:
        work = Path(folder)
        source = work / "mix.wav"
        # Keep all passes below the separator's per-file normalization
        # threshold. Restore input gain before subtracting each estimate.
        scale = max(1.0, float(np.max(np.abs(mix))))
        write_wav(source, _FORMAT, mix / scale)
        sw, kim, *instruments = spec.passes
        original = work / sw.id
        shifted = work / "shifted"
        needed = set(spec.stems) - {"instrumental", "other"}
        predict(sw, source, original, needed)
        # One more pass with channels swapped and the SW window grid moved
        # by half a stride. Undo both transformations before averaging.
        offset = 2 * round(_FORMAT.rate * SW_STRIDE_SECONDS / 2)
        swapped = (mix.reshape(-1, 2)[:, ::-1] / scale).ravel()
        shifted_input = work / "swapped.wav"
        write_wav(shifted_input, _FORMAT, np.pad(swapped, (offset, 0)))
        del swapped
        predict(sw, shifted_input, shifted, needed)
        shifted_input.unlink()

        def reference(stem: str) -> np.ndarray:
            second = consume(shifted, stem, offset).reshape(-1, 2)[:, ::-1]
            return (consume(original, stem) + second.ravel()) * (0.5 * scale)

        predict(kim, source, work / kim.id, {"vocals"})
        source.unlink()
        vocals = ensemble(consume(work / kim.id, "vocals") * scale, reference("vocals"),
                          token, specialist_weight=0.25)
        save("vocals", vocals)
        remaining = mix - vocals
        if not instruments:
            save("instrumental", remaining)
            return

        backing = work / "backing.wav"
        backing_scale = max(1.0, float(np.max(np.abs(remaining))))
        write_wav(backing, _FORMAT, remaining / backing_scale)
        for model in instruments:
            target = work / model.id
            stems = [stem for stem in model.stems if stem in needed and stem != "vocals"]
            predict(model, backing, target, set(stems))
            for stem in stems:
                specialist = consume(target, stem) * backing_scale
                # Give the fine-tuned rhythm models the lead. For guitar
                # and vocals keep more of SW's full-mix context.
                weight = 0.25 if stem == "guitar" else 0.75
                estimate = ensemble(specialist, reference(stem), token, specialist_weight=weight)
                save(stem, estimate)
                remaining -= estimate

        if "piano" in spec.stems:
            piano = reference("piano")
            save("piano", piano)
            remaining -= piano
        # Float WAV preserves peaks above 0 dBFS without clipping individual
        # stems. The sum reconstructs the decoded source up to rounding.
        save("other", remaining)
