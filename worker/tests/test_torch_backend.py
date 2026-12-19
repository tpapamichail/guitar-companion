"""The PyTorch backend against a fake python-audio-separator and torch.

The fakes mirror the audio-separator 0.49.1 surface the backend relies on
(verified in worker/.venv): ``Separator(**kwargs)`` runs
``check_ffmpeg_installed`` in its constructor, ``torch_device`` picks the
inference device at ``load_model`` time, ``separate_numpy`` returns
``{stem: (frames, 2) float32}`` with library stem names ("Vocals" for
Demucs, "vocals" for RoFormer), and inference loops iterate the
architecture module's ``tqdm``. A failed RoFormer load calls ``sys.exit(1)``.
"""

import os
import sys
import types
from pathlib import Path

import numpy as np
import pytest

from gc_worker import torch_backend
from gc_worker.catalog import find_model
from gc_worker.progress import CancelToken, JobCancelled
from gc_worker.stem_mix import IEEE_FLOAT, read_wav

MDXC = "audio_separator.separator.architectures.mdxc_separator"
APPLY = "audio_separator.separator.uvr_lib_v5.demucs.apply"
SEPARATOR = "audio_separator.separator.separator"


class FakeCuda:
    def __init__(self, available):
        self.available = available
        self.emptied = 0

    def is_available(self):
        return self.available

    def device_count(self):
        return 1 if self.available else 0

    def empty_cache(self):
        self.emptied += 1


class FakeLibrary:
    """Installs fake ``torch`` and ``audio_separator`` modules."""

    def __init__(self, monkeypatch, cuda=False, stems=("Vocals", "Drums", "Bass", "Other"),
                 load_error=None, ffmpeg=True):
        self.instances = []
        self.cuda = FakeCuda(cuda)
        self.torch = types.SimpleNamespace(__version__="2.16.0", device=lambda name: f"device({name})",
                                           cuda=self.cuda)
        lib = self

        class Separator:
            def __init__(self, **kwargs):
                self.kwargs = kwargs
                self.torch_device = "device(mps)"  # the library's own auto pick
                self.torch_device_mps = "device(mps)"
                self.model_instance = None
                self.loaded = None
                self.device_at_load = None
                lib.instances.append(self)
                self.check_ffmpeg_installed()

            def check_ffmpeg_installed(self):
                if not ffmpeg:
                    raise FileNotFoundError("ffmpeg")

            def download_file_if_not_exists(self, url, path):
                progress = sys.modules[SEPARATOR].tqdm(total=10)
                for _ in range(2):
                    progress.update(5)

            def load_model(self, filename):
                self.download_file_if_not_exists("https://example/model", "/x")
                if load_error is not None:
                    raise load_error
                self.loaded = filename
                self.device_at_load = self.torch_device
                self.model_instance = object()

            def separate_numpy(self, audio, rate):
                lib.received = (audio, rate)
                for _ in sys.modules[MDXC].tqdm(range(3)):
                    pass
                return {name: audio * (i + 1) / 10 for i, name in enumerate(stems)}

        self.separator_module = types.ModuleType(SEPARATOR)
        self.separator_module.tqdm = "real tqdm"
        package = types.ModuleType("audio_separator.separator")
        package.Separator = Separator
        mdxc = types.ModuleType(MDXC)
        mdxc.tqdm = "real tqdm"
        apply = types.ModuleType(APPLY)
        apply.tqdm = types.SimpleNamespace(tqdm="real tqdm")
        for name, module in {"torch": self.torch, "audio_separator": types.ModuleType("audio_separator"),
                             "audio_separator.separator": package, SEPARATOR: self.separator_module,
                             MDXC: mdxc, APPLY: apply}.items():
            monkeypatch.setitem(sys.modules, name, module)
        self.mdxc, self.apply = mdxc, apply
        monkeypatch.setattr(torch_backend, "PROGRESS_MODULES", (MDXC,))
        monkeypatch.setattr(torch_backend, "DEMUCS_PROGRESS_MODULES", (APPLY,))
        monkeypatch.setattr(torch_backend, "DOWNLOAD_MODULES", (SEPARATOR,))
        monkeypatch.setattr(torch_backend, "separator_version", lambda: "0.49.1")
        monkeypatch.setattr(torch_backend, "load_audio", self.load_audio)
        self.audio = np.stack([np.linspace(-0.5, 0.5, 1000), np.linspace(0.5, -0.5, 1000)]).astype(np.float32)

    def load_audio(self, path):
        assert Path(path).is_file()
        return self.audio


def make_backend(tmp_path, device="cpu", capabilities=frozenset()):
    status = torch_backend.BackendStatus(name="torch", available=True, device=device, devices=(device,),
                                         capabilities=capabilities)
    return torch_backend.create(tmp_path / "models", status)


def load(backend, model_id, events=None, token=None):
    backend.load(find_model(model_id, "torch").filename,
                 (lambda d, t: events.append((d, t))) if events is not None else (lambda *_: None),
                 token or CancelToken())


@pytest.fixture
def song(tmp_path):
    path = tmp_path / "song.wav"
    path.write_bytes(b"RIFF")
    return path


# -- devices ---------------------------------------------------------------

@pytest.mark.parametrize("requested, cuda, expected", [
    ("auto", True, ("cuda:0", ("cuda:0", "cpu"))),
    ("auto", False, ("cpu", ("cpu",))),
    ("cpu", True, ("cpu", ("cuda:0", "cpu"))),
    ("cuda", True, ("cuda:0", ("cuda:0", "cpu"))),
])
def test_device_selection_prefers_cuda_only_when_available(requested, cuda, expected):
    assert torch_backend.resolve_device(requested, cuda_available=cuda, cuda_count=1 if cuda else 0) == expected


def test_cuda_request_without_a_cuda_build_is_an_error_naming_the_fix():
    with pytest.raises(ValueError, match="GPU support"):
        torch_backend.resolve_device("cuda", cuda_available=False, cuda_count=0)


# -- probe -----------------------------------------------------------------

def test_probe_reports_the_library_and_selected_device(monkeypatch):
    FakeLibrary(monkeypatch, cuda=True)
    monkeypatch.setattr(torch_backend, "_transcription_available", lambda: False)
    status = torch_backend.probe("auto")
    assert (status.name, status.available, status.device) == ("torch", True, "cuda:0")
    assert status.devices == ("cuda:0", "cpu")
    assert status.separator_version == "0.49.1" and status.error is None
    assert status.capabilities == frozenset()


def test_probe_reports_transcription_only_when_its_libraries_exist(monkeypatch):
    FakeLibrary(monkeypatch)
    monkeypatch.setattr(torch_backend, "_transcription_available", lambda: True)
    assert torch_backend.probe("cpu").capabilities == frozenset({"transcription"})


def test_probe_reports_a_missing_library_instead_of_raising(monkeypatch):
    monkeypatch.setitem(sys.modules, "audio_separator", None)
    status = torch_backend.probe("auto")
    assert not status.available and status.device == "unavailable"
    assert "audio_separator" in status.error


def test_probe_reports_cuda_requested_on_a_cpu_build(monkeypatch):
    FakeLibrary(monkeypatch, cuda=False)
    status = torch_backend.probe("cuda")
    assert not status.available and "GPU support" in status.error


# -- load / unload ---------------------------------------------------------

def test_load_configures_the_separator_like_the_mlx_backend(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    monkeypatch.setenv("AUDIO_SEPARATOR_MODEL_DIR", "/elsewhere")
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    sep = lib.instances[0]
    assert sep.loaded == "htdemucs.yaml"
    assert sep.kwargs["model_file_dir"] == str(tmp_path / "models")
    # Decision 7: only attenuate a stem that would clip.
    assert sep.kwargs["normalization_threshold"] == 1.0
    assert sep.kwargs["demucs_params"]["shifts"] == 1
    # The library would otherwise read its models from elsewhere (decision 17).
    assert "AUDIO_SEPARATOR_MODEL_DIR" not in os.environ


def test_load_runs_on_the_probed_device_not_the_library_pick(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    load(make_backend(tmp_path, device="cuda:0"), "htdemucs")
    assert lib.instances[0].device_at_load == "device(cuda:0)"
    assert lib.instances[0].torch_device_mps is None


def test_sw_and_kim_use_overlapping_windows(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    load(backend, "bs-roformer-sw")
    backend.load("vocals_mel_band_roformer.ckpt", lambda *_: None, CancelToken())
    load(backend, "htdemucs")
    sw, kim, demucs = (s.kwargs for s in lib.instances)
    assert sw["mdxc_params"]["overlap"] == 4
    assert kim["mdxc_params"]["overlap"] == 2
    assert demucs["mdxc_params"]["overlap"] is None


def test_load_works_without_ffmpeg(tmp_path, monkeypatch):
    # The backend decodes and writes audio itself; FFmpeg is optional.
    lib = FakeLibrary(monkeypatch, ffmpeg=False)
    load(make_backend(tmp_path), "htdemucs")
    assert lib.instances[0].loaded == "htdemucs.yaml"


def test_download_progress_is_reported_and_tqdm_restored(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    events = []
    load(make_backend(tmp_path), "htdemucs", events)
    assert events == [(5, 10), (10, 10)]
    assert lib.separator_module.tqdm == "real tqdm"


def test_cancelled_download_raises_job_cancelled(tmp_path, monkeypatch):
    FakeLibrary(monkeypatch)
    token = CancelToken()
    token.cancel()
    with pytest.raises(JobCancelled):
        load(make_backend(tmp_path), "htdemucs", token=token)


def test_library_exit_on_a_bad_checkpoint_becomes_an_error(tmp_path, monkeypatch):
    FakeLibrary(monkeypatch, load_error=SystemExit(1))
    with pytest.raises(RuntimeError, match="could not load BS-Roformer-SW.ckpt"):
        load(make_backend(tmp_path), "bs-roformer-sw")


def test_unload_releases_the_model_and_the_cuda_cache(tmp_path, monkeypatch, song):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path, device="cuda:0")
    load(backend, "htdemucs")
    backend.unload()
    assert lib.cuda.emptied == 1
    with pytest.raises(RuntimeError, match="No model loaded"):
        backend.separate(str(song), str(tmp_path), {"vocals": "vocals"}, lambda *_: None, CancelToken())


def test_unload_on_cpu_does_not_touch_cuda(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    backend.unload()
    assert lib.cuda.emptied == 0


# -- separate --------------------------------------------------------------

def test_separate_writes_requested_names_as_float_stereo_44k(tmp_path, monkeypatch, song):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    out = tmp_path / "out"
    out.mkdir()
    names = {s: s for s in find_model("htdemucs", "torch").model_stems}
    backend.separate(str(song), str(out), names, lambda *_: None, CancelToken())
    assert sorted(p.name for p in out.iterdir()) == ["bass.wav", "drums.wav", "other.wav", "vocals.wav"]
    audio, rate = lib.received
    assert rate == 44100 and audio.shape == (1000, 2)
    fmt, samples = read_wav(out / "drums.wav")
    assert (fmt.tag, fmt.channels, fmt.rate, fmt.bits) == (IEEE_FLOAT, 2, 44100, 32)
    np.testing.assert_allclose(samples, (lib.audio.T * 0.2).ravel(), atol=1e-7)


def test_separate_reports_chunk_progress_and_restores_tqdm(tmp_path, monkeypatch, song):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    events = []
    out = tmp_path / "out"
    out.mkdir()
    backend.separate(str(song), str(out), {"vocals": "vocals", "drums": "drums", "bass": "bass", "other": "other"},
                     lambda d, t: events.append((d, t)), CancelToken())
    assert events == [(1, 3), (2, 3), (3, 3)]
    assert lib.mdxc.tqdm == "real tqdm"
    # Demucs calls ``tqdm.tqdm(...)`` on the module, so the module is replaced too.
    assert lib.apply.tqdm.tqdm == "real tqdm"


def test_demucs_progress_patch_keeps_the_module_shape(tmp_path, monkeypatch):
    lib = FakeLibrary(monkeypatch)
    seen = []
    with torch_backend._patched_progress(lambda d, t: seen.append(d), CancelToken()):
        for _ in lib.apply.tqdm.tqdm([1, 2]):
            pass
    assert seen == [1, 2]


def test_cancellation_between_chunks_writes_nothing(tmp_path, monkeypatch, song):
    FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    token = CancelToken()
    out = tmp_path / "out"
    out.mkdir()

    def cancel_after_first(done, total):
        token.cancel()

    with pytest.raises(JobCancelled):
        backend.separate(str(song), str(out), {"vocals": "vocals"}, cancel_after_first, token)
    assert list(out.iterdir()) == []


def test_missing_stem_from_the_library_is_an_error(tmp_path, monkeypatch, song):
    FakeLibrary(monkeypatch, stems=("Vocals", "Other"))
    backend = make_backend(tmp_path)
    load(backend, "htdemucs")
    out = tmp_path / "out"
    out.mkdir()
    with pytest.raises(RuntimeError, match="drums"):
        backend.separate(str(song), str(out), {"vocals": "vocals", "drums": "drums"}, lambda *_: None, CancelToken())


def test_decode_mix_is_interleaved_stereo(tmp_path, monkeypatch, song):
    lib = FakeLibrary(monkeypatch)
    mix = make_backend(tmp_path).decode_mix(str(song))
    np.testing.assert_array_equal(mix, lib.audio.T.ravel())


def test_mono_input_is_duplicated_and_surround_is_rejected(tmp_path, monkeypatch, song):
    lib = FakeLibrary(monkeypatch)
    backend = make_backend(tmp_path)
    lib.audio = np.array([0.1, 0.2, 0.3], dtype=np.float32)
    np.testing.assert_allclose(backend.decode_mix(str(song)), [0.1, 0.1, 0.2, 0.2, 0.3, 0.3])
    lib.audio = np.zeros((6, 10), dtype=np.float32)
    with pytest.raises(ValueError, match="mono or stereo"):
        backend.decode_mix(str(song))


# -- engine integration (fake library) -------------------------------------

def test_engine_runs_torch_jobs_with_the_mlx_output_contract(tmp_path, monkeypatch, song):
    from gc_worker.engine import SeparationEngine
    FakeLibrary(monkeypatch, stems=("vocals", "drums", "bass", "guitar", "piano", "other"))
    engine = SeparationEngine(tmp_path / "models", make_backend(tmp_path), converter_available=False)
    events = []
    result = engine.separate(str(song), str(tmp_path / "two"), "bs-roformer-sw-vocals", events.append, CancelToken())
    assert list(result) == ["vocals", "instrumental"]
    assert sorted(p.name for p in (tmp_path / "two").iterdir()) == ["instrumental.wav", "vocals.wav"]
    sizes = {read_wav(Path(p))[1].size for p in result.values()}
    assert sizes == {2000}
    assert any(e["type"] == "progress" and e["stage"] == "separating" for e in events)


def test_engine_removes_the_output_when_a_torch_job_is_cancelled(tmp_path, monkeypatch, song):
    from gc_worker.engine import SeparationEngine
    FakeLibrary(monkeypatch)
    engine = SeparationEngine(tmp_path / "models", make_backend(tmp_path), converter_available=False)
    token = CancelToken()

    def emit(event):
        if event.get("stage") == "separating" and event["type"] == "progress":
            token.cancel()

    with pytest.raises(JobCancelled):
        engine.separate(str(song), str(tmp_path / "out"), "htdemucs", emit, token)
    assert not (tmp_path / "out").exists()
