"""Local Whisper (transformers, PyTorch) transcription for the torch backend.

Same output contract as ``transcription.py`` (MLX): verbatim words with
start and end in source seconds. Only model files travel over the network.
transformers is imported lazily, so importing this module needs no torch.
"""

from __future__ import annotations

import math
from pathlib import Path
from typing import Any

import numpy as np
from huggingface_hub import snapshot_download

from .progress import CancelToken

REPO = "openai/whisper-small"
REVISION = "973afd24965f72e36ca33b3055d56a652f456b4d"
FILES = [
    "config.json", "generation_config.json", "model.safetensors", "preprocessor_config.json",
    "tokenizer.json", "tokenizer_config.json", "special_tokens_map.json", "added_tokens.json",
    "normalizer.json", "vocab.json", "merges.txt",
]
RATE = 16000


def model_path(folder: Path) -> Path:
    path = Path(folder) / "whisper-small" / REVISION
    if not all((path / name).is_file() for name in FILES):
        snapshot_download(repo_id=REPO, revision=REVISION, local_dir=path,
                          allow_patterns=FILES, token=False)
    return path


def build_pipeline(path: Path, device: str) -> Any:
    from transformers import pipeline
    return pipeline("automatic-speech-recognition", model=str(path), device=device)


def load_audio(path: str) -> np.ndarray:
    import librosa
    audio, _ = librosa.load(path, sr=RATE, mono=True, dtype=np.float32)
    return audio


def transcribe(folder: Path, path: str, language: str, token: CancelToken, device: str) -> list[dict]:
    token.check()
    asr = build_pipeline(model_path(folder), device)
    audio = load_audio(path)
    token.check()
    options = {"task": "transcribe"} if language == "auto" else {"language": language, "task": "transcribe"}
    # 30 s windows: the pipeline aligns words per window and stitches them
    # back on the source clock.
    result = asr({"raw": audio, "sampling_rate": RATE}, return_timestamps="word",
                 chunk_length_s=30, batch_size=1, generate_kwargs=options)
    token.check()
    words = []
    for chunk in result.get("chunks") or []:
        text = str(chunk.get("text", "")).strip()
        start, end = (chunk.get("timestamp") or (None, None))[:2]
        if not text or start is None or end is None:
            continue
        start, end = float(start), float(end)
        if math.isfinite(start) and math.isfinite(end):
            words.append({"word": text, "start": start, "end": end})
    return words
