"""Local Cohere Transcribe 2 Nano adapter. Only model files travel over the network."""

from __future__ import annotations

import math
from pathlib import Path

from huggingface_hub import snapshot_download

from .progress import CancelToken

REPO = "mlx-community/cohere-transcribe-2.0-nano-8bit"
REVISION = "a672c2ff33b580749bd81473b4526a1a0b021e9f"
FILES = [
    "model.safetensors", "model.safetensors.index.json", "config.json",
    "generation_config.json", "processor_config.json", "special_tokens_map.json",
    "tokenizer.json", "tokenizer_config.json", "chat_template.jinja",
    "alignment_tokenizer/tokenizer.json", "alignment_tokenizer/tokenizer_config.json",
]


def model_path(folder: Path) -> Path:
    path = folder / "cohere-transcribe-2-nano" / REVISION
    if not all((path / name).is_file() for name in FILES):
        snapshot_download(repo_id=REPO, revision=REVISION, local_dir=path,
                          allow_patterns=FILES, token=False)
    return path


def load_model(folder: Path):
    from mlx_audio.stt import load
    return load(model_path(folder), strict=True)


def transcribe(folder: Path, path: str, language: str, token: CancelToken) -> list[dict]:
    model = load_model(folder)
    token.check()
    result = model.generate(path, language=language, transcript_mode="verbatim", word_timestamps=True)
    token.check()
    words = []
    for segment in result.segments or []:
        for item in segment.get("words", []):
            start, end = float(item["start"]), float(item["end"])
            if math.isfinite(start) and math.isfinite(end):
                words.append({"word": item["word"], "start": start, "end": end})
    return words
