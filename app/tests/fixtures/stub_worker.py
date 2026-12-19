"""Protocol-faithful fake worker for the client tests. Behaviour is chosen by model id:
ok | slow (until cancelled) | fail | crash.

Copy of Tests/GuitarCompanionCoreTests/Fixtures/stub_worker.py; the transcription
check compares the file name (not "/tmp/...") so it works on every OS."""
import json, os, sys, time, threading

cancelled = set()
lock = threading.Lock()

def emit(ev):
    with lock:
        sys.stdout.write(json.dumps(ev) + "\n"); sys.stdout.flush()

def job(req):
    rid, model = req["id"], req["model"]
    emit({"type": "accepted", "id": rid})
    emit({"type": "status", "id": rid, "stage": "loading_model"})
    emit({"type": "status", "id": rid, "stage": "separating"})
    if model == "crash":
        os._exit(3)
    if model == "fail":
        emit({"type": "error", "id": rid, "code": "separation_failed", "message": "boom"}); return
    steps = 1000 if model == "slow" else 2
    for i in range(steps):
        if rid in cancelled:
            emit({"type": "cancelled", "id": rid}); return
        emit({"type": "progress", "id": rid, "stage": "separating", "fraction": (i + 1) / steps})
        time.sleep(0.01)
    os.makedirs(req["output_dir"])
    stems = {}
    for s in ("vocals", "instrumental"):
        p = os.path.join(req["output_dir"], s + ".wav"); open(p, "wb").close(); stems[s] = p
    emit({"type": "status", "id": rid, "stage": "finalizing"})
    emit({"type": "result", "id": rid, "stems": stems, "elapsed_s": 0.5, "echo_input": req["input"]})

for line in sys.stdin:
    req = json.loads(line)
    t = req["type"]
    if t == "hello":
        emit({"type": "hello", "id": req["id"], "protocol": 1, "mlx_device": "gpu:0", "separator_version": "stub", "transcription": True, "pid": os.getpid()})
    elif t == "list_models":
        emit({"type": "models", "id": req["id"], "models": [{"id": "ok", "display_name": "OK", "architecture": "Stub", "mode": "vocals", "stems": ["vocals", "instrumental"], "quality_tiers": ["balanced"], "approx_download_mb": 1, "license_note": "", "installed": False}]})
    elif t == "transcribe":
        emit({"type": "accepted", "id": req["id"]})
        if req["input"].endswith("slow.wav"):
            continue
        if req["language"] == "el" and os.path.basename(req["input"]) == "vocals ; $.wav":
            emit({"type": "transcription", "id": req["id"], "words": [{"word": "Κύμα", "start": 2.5, "end": 3.0}]})
        else:
            emit({"type": "error", "id": req["id"], "code": "invalid_input", "message": "unexpected request"})
    elif t == "separate":
        threading.Thread(target=job, args=(req,), daemon=True).start()
    elif t == "cancel":
        cancelled.add(req["id"])
    elif t == "shutdown":
        break
