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
  mlx-audio installed; PyTorch with transformers installed); never assumed
  per OS.
* `separator_version` (optional) and `startup_error` (optional, why the
  backend is unavailable).

`list_models` returns the catalog of the active backend. A model id shared
by two backends always produces the same stems; only MLX entries use
`requires_conversion`. The PyTorch catalog is `bs-roformer-sw-vocals`,
`bs-roformer-sw`, `htdemucs`, `htdemucs-ft`, `studio-vocals` and
`studio-band4` (see "PyTorch backend" below for what is missing and why).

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
`transcription_unsupported` immediately (no `accepted`). On MLX, Cohere
Transcribe 2 Nano runs on the same job thread as separation, releasing the
separator first; on PyTorch, `openai/whisper-small` (transformers ASR
pipeline, word timestamps, 30 s windows, ~970 MB pinned snapshot under
`<model-dir>/whisper-small/<revision>/`) does the same on the backend's
device. `auto` lets Whisper detect the language. It returns verbatim words in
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
  and clears the MLX cache (PyTorch: `torch.cuda.empty_cache()` on CUDA),
  bounding memory use.
* If the worker dies, every pending request fails with `workerExited` and
  the next request relaunches it (`WorkerClient`).

## PyTorch backend (`--backend torch`)

`gc_worker/torch_backend.py` adapts python-audio-separator 0.49.1 (the only
module importing `audio_separator` or `torch`, both lazily).

* **Devices.** `--device auto` uses `cuda:0` when `torch.cuda.is_available()`
  and `cpu` otherwise; `cpu` forces the CPU; `cuda` on a build without a usable
  GPU makes the backend unavailable (`startup_error` names the fix). Apple's MPS
  is never used (MLX serves Apple Silicon). `devices` lists `cuda:N` and `cpu`.
* **Audio I/O.** The worker decodes the input with librosa (libsndfile: WAV,
  AIFF, FLAC, MP3, OGG; other formats such as M4A/AAC need FFmpeg on `PATH`)
  and runs `Separator.separate_numpy`. Every stem is a stereo 44.1 kHz 32-bit
  float WAV of the input's length. FFmpeg is otherwise not needed.
* **Models.** Files are downloaded flat into `--model-dir`, the same names the
  MLX backend keeps before conversion, so one model folder serves both:
  SW = `BS-Roformer-SW.ckpt` + `.yaml`; HT-Demucs = `htdemucs.yaml` +
  `955717e8-8726e21a.th`; HT-Demucs FT = `htdemucs_ft.yaml` + four `.th`
  files; Kim (Studio) = `vocals_mel_band_roformer.ckpt` + `.yaml`. The
  library's `AUDIO_SEPARATOR_MODEL_DIR` variable is removed at start.
  Downloads go to `<file>.<pid>.partial` and are renamed when complete; a
  failed or cancelled load removes every file it created.
* **Not on PyTorch:** `zfturbo-vocals-v1` (not in audio-separator's model
  list) and `studio-band6` (Becruily guitar does not load in 0.49.1: its
  MelBand mask estimator ignores `mlp_expansion_factor`).
* **Settings.** `normalization_threshold=1.0` (only attenuate a clipping stem),
  Demucs `shifts=1` (as on MLX), MDXC windows per chunk 4 for SW and 2 for Kim
  (about the MLX strides).
* **Progress and cancellation.** The `tqdm` loops of the MDXC/MDX/VR modules,
  Demucs' `apply.tqdm.tqdm` and the download loop are replaced during a job,
  so progress and cancellation work as on MLX (between chunks).

### Installing

Extras in `worker/pyproject.toml` (one universal `uv.lock`):

* `torch-cpu`: audio-separator + torch + transformers; on Linux and Windows
  torch/torchvision come from `https://download.pytorch.org/whl/cpu` (no CUDA
  libraries). Developer setup: `uv sync --locked --extra torch-cpu`.
* `torch-cuda` (conflicts with `torch-cpu`): the same with CUDA 13.2 wheels
  from `https://download.pytorch.org/whl/cu132` (Linux x64, Windows x64).
  Developer setup: `uv sync --locked --extra torch-cuda`.
* MLX packages install only on macOS arm64.

**Install GPU support (packaged app).** Packages ship torch-cpu. GPU support
is an optional, user-initiated download that swaps torch for the CUDA build
inside the worker runtime:

1. At build time, export hash-locked requirements next to the runtime:
   `uv export --locked --no-dev --no-emit-project --extra torch-cuda -o torch-cuda.txt`
   (and `--extra torch-cpu -o torch-cpu.txt` to switch back).
2. On request, the app runs the bundled `uv` with an argv array (no shell):
   `uv pip install --python <runtime python> --require-hashes
   --extra-index-url https://download.pytorch.org/whl/cu132
   --index-strategy unsafe-best-match -r <runtime>/torch-cuda.txt`
   (verified with `--dry-run` for `x86_64-manylinux_2_28` and
   `x86_64-pc-windows-msvc`: torch 2.16.0+cu132, torchvision 0.29.2+cu132,
   the nvidia-* runtime wheels; several GB).
3. The app restarts the worker; `hello.devices` then contains `cuda:0` and
   `--device auto` selects it. Undo with `torch-cpu.txt` and the `cpu` index.

In the app (`gc::app::GpuSupport`, Settings → AI Engine → GPU support): the
packaged runtime keeps `worker/uv` (`worker/uv.exe`), `worker/torch-cuda.txt`
and `worker/torch-cpu.txt` next to `worker/python/`. The entry is shown on
Windows and Linux packages only; without an NVIDIA driver
(`/proc/driver/nvidia/version`, `%SystemDrive%\Windows\System32\nvcuda.dll`)
it explains the requirement instead of offering the install, and once the
worker reports a `cuda` device it says GPU support is installed. The user
confirms the download; uv runs in the background with the inherited
environment (proxy settings), it can be cancelled, its last error line is
shown on failure, and on success the worker restarts.

CUDA separation itself is untested here (no NVIDIA GPU); only the device
selection is unit-tested.
