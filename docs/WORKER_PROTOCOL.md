# Worker protocol (v1)

The macOS app talks to the Python worker (`worker/gc_worker`) over the
worker's **stdin/stdout using JSON Lines**: one UTF-8 JSON object per line.
stdout carries protocol events only; everything the ML stack prints is
redirected to stderr, which the app appends to
`~/Library/Application Support/GuitarCompanion/Logs/worker.log`.

Launch (no shell, arguments passed as an argv array):

    <venv>/bin/python -I -m gc_worker --model-dir <Application Support>/GuitarCompanion/Models \
        [--backend auto|mlx|torch] [--device auto|cpu|cuda]

`--backend auto` (default) tries MLX first on Apple Silicon (macOS arm64) and
then PyTorch; elsewhere it uses PyTorch. `--device auto` (default) lets the
backend choose; MLX accepts `cpu` but not `cuda`. Backend libraries are
imported lazily, so the worker always starts and answers `hello` and
`list_models`. When no backend works, `hello` carries `startup_error`,
every model is listed with `available: false` and jobs fail with
`model_load_failed`.

The environment is minimal: `PATH` (Homebrew + system, for ffmpeg), `HOME`,
`HF_HUB_DISABLE_TELEMETRY=1`, `DO_NOT_TRACK=1`, `PYTHONUNBUFFERED=1`.

## Requests (app → worker)

Every request has a non-empty string `id`, echoed on every related event.

| type          | fields                                      | response events |
|---------------|---------------------------------------------|-----------------|
| `hello`       | –                                           | `hello` |
| `list_models` | –                                           | `models` |
| `separate`    | `input`, `output_dir` (absolute paths), `model` (catalog id) | `accepted`, `status`*, `progress`*, then exactly one of `result` / `error` / `cancelled` |
| `transcribe`  | `input` (absolute vocals path), `language` (supported code or `auto`) | `accepted`, then `transcription`, `error` or `cancelled` |
| `cancel`      | `id` = the running job id                   | the job ends with `cancelled` |
| `shutdown`    | –                                           | worker cancels any job and exits 0 |

`output_dir` must not exist; the worker creates it and removes it again on
failure or cancellation, so a partial result is never left behind.

## Events (worker → app)

```jsonc
{"type":"hello","id":"…","protocol":1,"worker_version":"0.1.0","backend":"mlx","device":"gpu:0","devices":["gpu:0","cpu:0"],
  "transcription":true,"mlx_device":"gpu:0","separator_version":"0.1.20"}
{"type":"models","id":"…","models":[{"id":"zfturbo-vocals-v1","display_name":"…","architecture":"MelBand-RoFormer",
  "mode":"vocals","stems":["vocals","instrumental"],"quality_tiers":["balanced"],"approx_download_mb":68,
  "license_note":"…","installed":true,"requires_conversion":false,"available":true}]}
{"type":"accepted","id":"…"}
{"type":"status","id":"…","stage":"downloading_model|loading_model|separating|finalizing"}
{"type":"progress","id":"…","stage":"downloading_model|separating","fraction":0.42}
{"type":"result","id":"…","stems":{"vocals":"/abs/vocals.wav","instrumental":"/abs/instrumental.wav"},"elapsed_s":2.07}
{"type":"transcription","id":"…","words":[{"word":"Hello","start":1.02,"end":1.56}]}
{"type":"error","id":"…","code":"…","message":"…"}
{"type":"cancelled","id":"…"}
```

`hello` fields (all additive in v1; older clients ignore them):

* `backend`: `mlx` or `torch`, the backend serving this worker (when none is
  available, the preferred one, with `device` = `unavailable`).
* `device`: the device in use, e.g. `gpu:0` or `cpu:0` (MLX), `cpu` or
  `cuda:0` (PyTorch); `devices`: the devices the backend could use.
* `mlx_device`: kept for v1 clients; equals `device` on MLX and is
  `unavailable` on any other backend.
* `transcription`: true only when the backend can transcribe (MLX with
  mlx-audio installed); never assumed per OS.
* `separator_version` (optional) and `startup_error` (optional, why the
  backend is unavailable).

`list_models` returns the catalog of the active backend. A model id shared
by two backends always produces the same stems; only MLX entries use
`requires_conversion`.

`progress` is emitted only when measurable: the model download and the
model's chunk loop. Very short inputs may run as one compiled batch and
report no separating progress.

`requires_conversion` marks models shipped as PyTorch checkpoints; they are
converted once to MLX safetensors on first load. `available` is false when
such a model is neither converted yet nor convertible (worker installed
without the `convert` extra); the app lists it as unavailable with the reason.
A failed or cancelled load removes the files it created in the model folder.

The `studio` quality tier uses `studio-vocals`, `studio-band4` or `studio-band6`.
Each ID returns the same stem names as its standard mode. The estimated
download counts only missing models. Studio requires a converter unless
all components are installed. Loading and download stages can recur
between passes. Separating progress counts completed passes plus the
current pass fraction. Download progress is local to the current file.
All intermediate files live in a temporary directory under the job output.
The final files are stereo 44.1 kHz 32-bit float WAVs.

The client checks the optional `transcription` capability in `hello` before
sending `transcribe`; without it the worker answers `error`
`transcription_unsupported` immediately (no `accepted`). Cohere Transcribe 2 Nano runs on the same job thread
as separation, releasing the separator first. It returns verbatim words in
source seconds. The Swift core groups them into timed lyric lines. Cancellation
discards the result immediately on the client. The worker checks cancellation
before loading, before inference and after inference.

Error codes: `transcription_failed`, `transcription_unsupported`, `protocol_error` (id may be null), `busy` (a job is already
running — one job at a time), `unknown_model`, `input_not_found`,
`output_exists`, `converter_missing` (model needs conversion, PyTorch not
installed), `model_load_failed`, `separation_failed`, `internal_error`.

## Concurrency, cancellation, memory

* One control loop reads stdin; every separation runs on the same
  long-lived job thread, because MLX streams are thread-local and a model
  loaded by one job must stay usable by the next.
* The worker is idle again before it writes a job's terminal event
  (`result`, `transcription`, `error`, `cancelled`), so the next job may be sent immediately.
* A catalog entry may combine model stems after separation (`mixdowns`):
  the vocals *max* tier runs BS-RoFormer SW and sums its five non-vocal
  stems into `instrumental`, in the source's WAV sample format.
* Cancellation is cooperative: the worker replaces the library's `tqdm`
  progress loops with a reporter that raises between chunks (sub-second
  latency on M4). The app can always fall back to terminating the process.
* At most one model is resident. Switching models unloads the previous one
  and clears the MLX cache, bounding unified-memory use.
* If the worker dies, every pending request fails with `workerExited` and
  the next request relaunches it (`WorkerClient`).
