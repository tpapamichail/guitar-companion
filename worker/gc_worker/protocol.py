"""JSON Lines request decoding and event encoding."""

from __future__ import annotations

import json
import os
from typing import Any

REQUEST_TYPES = {"hello", "list_models", "separate", "transcribe", "cancel", "shutdown"}
LANGUAGES = ("auto", "ar", "de", "el", "en", "es", "fr", "it", "ja", "ko", "nl", "pl", "pt", "vi", "zh")
SEPARATE_FIELDS = ("input", "output_dir", "model")


class ProtocolError(ValueError):
    """Raised when a request line is malformed."""


def decode_request(line: str) -> dict[str, Any]:
    try:
        req = json.loads(line)
    except json.JSONDecodeError as exc:
        raise ProtocolError(f"invalid JSON: {exc.msg}") from None
    if not isinstance(req, dict):
        raise ProtocolError("invalid JSON: request must be an object")
    if req.get("type") not in REQUEST_TYPES:
        raise ProtocolError(f"unknown request type: {req.get('type')!r}")
    if not isinstance(req.get("id"), str) or not req["id"]:
        raise ProtocolError("request requires a non-empty string id")
    if req["type"] == "transcribe":
        if not isinstance(req.get("input"), str) or not os.path.isabs(req["input"]):
            raise ProtocolError("transcribe requires an absolute input path")
        if req.get("language") not in LANGUAGES:
            raise ProtocolError("unsupported transcription language")
    if req["type"] == "separate":
        for field in SEPARATE_FIELDS:
            if not isinstance(req.get(field), str) or not req[field]:
                raise ProtocolError(f"separate requires field {field!r}")
        for field in ("input", "output_dir"):
            if not os.path.isabs(req[field]):
                raise ProtocolError(f"{field} must be an absolute path")
    return req


def encode_event(event: dict[str, Any]) -> str:
    # json.dumps escapes embedded newlines, so one event is always one line.
    return json.dumps(event, ensure_ascii=False, separators=(",", ":")) + "\n"
