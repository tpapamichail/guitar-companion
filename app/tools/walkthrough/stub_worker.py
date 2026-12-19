#!/usr/bin/env python3
"""Stand-in for `python -m gc_worker` in the debug walkthrough (CI has no GPU
and no models). Point GC_WORKER_PYTHON at this file: it ignores its arguments,
speaks protocol v1 and "separates" a fixture.py song by rendering its parts
as stems (the input's length decides the duration). Standard library only."""
import json
import os
import sys
import threading
import time
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fixture  # noqa: E402

MODELS = [
    {"id": "stub-vocals", "display_name": "Stub Vocals", "architecture": "Stub", "mode": "vocals",
     "stems": ["vocals", "instrumental"], "quality_tiers": ["balanced"]},
    {"id": "stub-band4", "display_name": "Stub 4 Stems", "architecture": "Stub", "mode": "band4",
     "stems": ["vocals", "drums", "bass", "other"], "quality_tiers": ["balanced"]},
    {"id": "stub-band6", "display_name": "Stub 6 Stems", "architecture": "Stub", "mode": "band6",
     "stems": ["vocals", "drums", "bass", "guitar", "piano", "other"], "quality_tiers": ["balanced"]},
]
PARTS = {"instrumental": ("drums", "bass", "guitar", "piano"), "other": ("guitar", "piano")}
cancelled = set()
lock = threading.Lock()


def emit(event):
    with lock:
        sys.stdout.write(json.dumps(event) + "\n")
        sys.stdout.flush()


def separate(req):
    rid, model = req["id"], next((m for m in MODELS if m["id"] == req["model"]), None)
    emit({"type": "accepted", "id": rid})
    if model is None:
        emit({"type": "error", "id": rid, "code": "unknown_model", "message": req["model"]})
        return
    emit({"type": "status", "id": rid, "stage": "loading_model"})
    try:
        with wave.open(req["input"], "rb") as source:
            seconds = source.getnframes() / source.getframerate()
    except Exception as exc:  # not a WAV: still answer with a short song
        sys.stderr.write(f"stub worker: {exc}\n")
        seconds = 8.0
    for i in range(10):
        if rid in cancelled:
            emit({"type": "cancelled", "id": rid})
            return
        emit({"type": "progress", "id": rid, "stage": "separating", "fraction": (i + 1) / 10})
        time.sleep(0.15)
    os.makedirs(req["output_dir"])
    stems = {}
    for stem in model["stems"]:
        path = os.path.join(req["output_dir"], stem + ".wav")
        fixture.write(path, fixture.render(PARTS.get(stem, (stem,)), seconds))
        stems[stem] = path
    emit({"type": "status", "id": rid, "stage": "finalizing"})
    emit({"type": "result", "id": rid, "stems": stems, "elapsed_s": 1.5})


for line in sys.stdin:
    req = json.loads(line)
    kind = req["type"]
    if kind == "hello":
        emit({"type": "hello", "id": req["id"], "protocol": 1, "worker_version": "stub", "backend": "torch",
              "device": "cpu", "devices": ["cpu"], "transcription": False, "separator_version": "stub",
              "pid": os.getpid()})
    elif kind == "list_models":
        emit({"type": "models", "id": req["id"], "models": [
            dict(m, approx_download_mb=1, license_note="stub", installed=True) for m in MODELS]})
    elif kind == "separate":
        threading.Thread(target=separate, args=(req,), daemon=True).start()
    elif kind == "cancel":
        cancelled.add(req["id"])
    elif kind == "transcribe":
        emit({"type": "accepted", "id": req["id"]})
        emit({"type": "error", "id": req["id"], "code": "transcription_unsupported", "message": "stub"})
    elif kind == "shutdown":
        break
