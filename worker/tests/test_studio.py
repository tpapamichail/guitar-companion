"""Studio separation without MLX, network access or model weights."""

from pathlib import Path

import numpy as np
import pytest

from gc_worker.catalog import model_entries
from gc_worker.engine import EngineError, SeparationEngine
from gc_worker.progress import CancelToken, JobCancelled
from gc_worker.stem_mix import IEEE_FLOAT, PCM, WavFormat, read_wav, write_wav

STEREO = WavFormat(IEEE_FLOAT, 2, 44100, 32)
SW = "BS-Roformer-SW.ckpt"
KIM = "vocals_mel_band_roformer.ckpt"
FT = "htdemucs_ft.yaml"
GUITAR = "becruily_guitar.ckpt"


def test_studio_requires_exactly_its_own_models_and_counts_only_missing_downloads(tmp_path):
    def entries():
        return {m["mode"]: m for m in model_entries(tmp_path, converter_available=False)
                if m["quality_tiers"] == ["studio"]}

    assert set(entries()) == {"vocals", "band4", "band6"}
    assert not any(m["available"] for m in entries().values())
    assert all(m["available"] for m in model_entries(tmp_path, True) if m["quality_tiers"] == ["studio"])
    for filename in ("BS-Roformer-SW.safetensors", "vocals_mel_band_roformer.safetensors",
                     "vocals_mel_band_roformer.yaml"):
        (tmp_path / filename).touch()
    assert entries()["vocals"]["installed"] and entries()["vocals"]["available"]
    assert not entries()["band4"]["available"]
    (tmp_path / "demucs-mlx").mkdir()
    (tmp_path / "demucs-mlx/htdemucs_ft.safetensors").touch()
    assert entries()["band4"]["installed"]
    assert entries()["band6"]["approx_download_mb"] == 46
    assert not entries()["band6"]["installed"]
    (tmp_path / "becruily_guitar.safetensors").touch()
    (tmp_path / "becruily_guitar.yaml").touch()
    assert entries()["band6"]["available"] and entries()["band6"]["installed"]


class StudioBackend:
    name = "mlx"
    device = "cpu"
    capabilities = frozenset()

    def __init__(self, problem=None):
        self.problem = problem
        self.loaded = None
        self.inputs = {}
        self.references = []

    def load(self, filename, on_progress, token):
        assert self.loaded is None
        if self.problem == "load" and self.inputs:
            raise RuntimeError("model unavailable")
        self.loaded = filename

    def unload(self):
        self.loaded = None

    def decode_mix(self, path):
        return read_wav(Path(path))[1].astype(np.float32)

    def separate(self, input_path, output_dir, names, on_progress, token):
        audio = self.decode_mix(input_path)
        self.inputs[self.loaded] = audio
        if self.loaded == SW:
            self.references.append(audio)
        on_progress(1, 2)
        if self.loaded == FT and self.problem == "cancel":
            token.cancel()
        values = {SW: {"vocals": .08, "guitar": .04, "drums": .01, "bass": .02, "piano": .03},
                  KIM: {"vocals": .12}, FT: {"drums": .03, "bass": .04}, GUITAR: {"guitar": .06}}
        for name, output in names.items():
            samples = np.full_like(audio, values[self.loaded].get(name, 0))
            fmt = STEREO
            if self.loaded == FT:
                fmt = WavFormat(PCM, 2, 44100, 16)
                samples *= fmt.full_scale
                if self.problem == "length":
                    samples = samples[:-2]
            if self.loaded == KIM and self.problem == "nan":
                samples[0] = np.nan
            write_wav(Path(output_dir) / f"{output}.wav", fmt, samples)
        on_progress(2, 2)


def separate(tmp_path, backend, mode, events):
    song = tmp_path / "original.wav"
    write_wav(song, STEREO, np.tile([.5, -.2], 33001))
    original = song.read_bytes()
    try:
        engine = SeparationEngine(tmp_path / "models", backend, converter_available=True)
        return engine.separate(str(song), str(tmp_path / "out"), "studio-" + mode,
                               events.append, CancelToken())
    finally:
        assert song.read_bytes() == original


@pytest.mark.parametrize("mode,models,stems", [
    ("vocals", {SW, KIM}, ["vocals", "instrumental"]),
    ("band4", {SW, KIM, FT}, ["vocals", "drums", "bass", "other"]),
    ("band6", {SW, KIM, FT, GUITAR}, ["vocals", "drums", "bass", "guitar", "piano", "other"]),
])
def test_studio_runs_specialists_in_sequence_and_reconstructs_mix(tmp_path, mode, models, stems):
    backend = StudioBackend()
    events = []
    result = separate(tmp_path, backend, mode, events)
    assert list(result) == stems
    assert set(backend.inputs) == models
    assert set((tmp_path / "out").iterdir()) == set(map(Path, result.values()))
    audio = {name: read_wav(Path(path))[1] for name, path in result.items()}
    source = backend.decode_mix(tmp_path / "original.wav")
    np.testing.assert_allclose(sum(audio.values()), source, atol=1e-6)
    first, shifted = backend.references
    np.testing.assert_array_equal(first, source)
    assert len(shifted) > len(first)
    assert not shifted[:-len(first)].any()
    np.testing.assert_array_equal(shifted[-len(first):].reshape(-1, 2), first.reshape(-1, 2)[:, ::-1])
    assert .08 < audio["vocals"].mean() < .10
    for specialist in models & {FT, GUITAR}:
        np.testing.assert_allclose(backend.inputs[specialist], source - audio["vocals"], atol=1e-6)
    if FT in models:
        assert .01 < audio["drums"].mean() < .03
        assert .02 < audio["bass"].mean() < .04
    if GUITAR in models:
        assert .04 < audio["guitar"].mean() < .05
        np.testing.assert_allclose(audio["piano"], .03, atol=1e-6)
    progress = [e["fraction"] for e in events if e["type"] == "progress" and e["stage"] == "separating"]
    assert progress == sorted(progress) and progress[-1] == 1
    assert events[-1]["stage"] == "finalizing"


@pytest.mark.parametrize("problem", ["cancel", "load", "length", "nan"])
def test_studio_aborts_and_cleans_up_after_later_failure(tmp_path, problem):
    backend = StudioBackend(problem)
    with pytest.raises(JobCancelled if problem == "cancel" else EngineError) as error:
        separate(tmp_path, backend, "band6", [])
    if problem != "cancel":
        assert error.value.code == ("model_load_failed" if problem == "load" else "separation_failed")
    assert not (tmp_path / "out").exists()
    assert GUITAR not in backend.inputs


def test_agreement_preserves_shared_signal_and_suppresses_unconfirmed_bleed():
    from gc_worker.studio import ensemble
    t = np.arange(90001) * (2 * np.pi / 2048)
    shared = np.column_stack([np.sin(15*t), np.sin(33*t)]).ravel().astype(np.float32)
    leak = np.repeat(np.cos(110*t), 2).astype(np.float32)
    np.testing.assert_allclose(ensemble(shared, shared, CancelToken()), shared, atol=1e-6)
    cleaned = ensemble(shared + leak, shared, CancelToken())
    assert .3 < np.dot(cleaned, leak) / np.dot(leak, leak) < .74
    assert np.dot(cleaned, shared) / np.dot(shared, shared) > .99


def test_second_reference_is_aligned_back_to_the_original_stereo_clock(tmp_path):
    class Echo(StudioBackend):
        def separate(self, input_path, output_dir, names, on_progress, token):
            signal = self.decode_mix(input_path)
            for name in names:
                samples = signal if name == "piano" else signal * 0.1
                write_wav(Path(output_dir) / f"{name}.wav", STEREO, samples)

    source = np.random.default_rng(42).uniform(-.4, .4, 10912).astype(np.float32)
    song = tmp_path / "short.wav"
    write_wav(song, STEREO, source)
    engine = SeparationEngine(tmp_path / "models", Echo(), converter_available=True)
    result = engine.separate(str(song), str(tmp_path / "out"), "studio-band6", lambda _: None, CancelToken())
    np.testing.assert_allclose(read_wav(Path(result["piano"]))[1], source, atol=1e-6)


def test_disputed_voice_frequencies_cannot_dominate_the_reference():
    from gc_worker.studio import ensemble
    x = np.ones(512, dtype=np.float32)
    y = ensemble(x, np.zeros_like(x), CancelToken(), specialist_weight=.25)
    assert .15 < y.mean() < .25


def test_studio_discards_unused_intermediates_before_the_next_specialist(tmp_path):
    class Inspect(StudioBackend):
        def separate(self, input_path, output_dir, names, on_progress, token):
            if self.loaded == GUITAR:
                working = Path(output_dir).parent
                # Only the vocal-free input and the two guitar/piano
                # references should still occupy space here.
                assert sorted(p.name for p in working.rglob("*.wav")) == [
                    "backing.wav", "guitar.wav", "guitar.wav", "piano.wav", "piano.wav"]
            super().separate(input_path, output_dir, names, on_progress, token)

    separate(tmp_path, Inspect(), "band6", [])
