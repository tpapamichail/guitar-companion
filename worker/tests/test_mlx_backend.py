import os

from gc_worker.mlx_backend import MLXBackend


def test_backend_keeps_converted_demucs_weights_inside_model_dir(tmp_path, monkeypatch):
    monkeypatch.delenv("MLX_AUDIO_SEPARATOR_DEMUCS_CACHE_DIR", raising=False)
    monkeypatch.delenv("MLX_AUDIO_SEPARATOR_NO_LEGACY_CACHE", raising=False)
    MLXBackend(tmp_path)
    assert os.environ["MLX_AUDIO_SEPARATOR_DEMUCS_CACHE_DIR"] == str(tmp_path / "demucs-mlx")
    # Never adopt models from a cache outside the app's model folder.
    assert os.environ["MLX_AUDIO_SEPARATOR_NO_LEGACY_CACHE"] == "1"


def test_sw_uses_overlapping_windows_without_changing_other_models(tmp_path, monkeypatch):
    import sys
    from types import SimpleNamespace
    from gc_worker.catalog import find_model
    from gc_worker.progress import CancelToken

    calls = []

    def separator(**kwargs):
        calls.append(kwargs)
        return SimpleNamespace(_set_strict_separation_errors=lambda _: None, load_model=lambda _: None)

    monkeypatch.setitem(sys.modules, "mlx_audio_separator", SimpleNamespace(Separator=separator))
    monkeypatch.setattr("gc_worker.mlx_backend.DOWNLOAD_MODULES", ())
    backend = MLXBackend(tmp_path)
    for name in ("bs-roformer-sw", "bs-roformer-sw-vocals", "zfturbo-vocals-v1"):
        backend.load(find_model(name).filename, lambda *_: None, CancelToken())
    for config in calls[:2]:
        assert 0 < config["mdxc_params"]["overlap"] <= 4.65
        assert config["normalization_threshold"] == 1
    assert "mdxc_params" not in calls[2]


def test_studio_guitar_verifies_download_before_conversion(tmp_path):
    import pytest
    from gc_worker.mlx_backend import studio_model_files

    def corrupt(url, target):
        assert url.startswith("https://huggingface.co/becruily/")
        from pathlib import Path
        Path(target).write_bytes(b"truncated")

    with pytest.raises(ValueError, match="SHA-256"):
        studio_model_files(tmp_path, "becruily_guitar.ckpt", corrupt)
    assert list(tmp_path.iterdir()) == []


def test_studio_guitar_uses_cached_safetensors_offline(tmp_path):
    from gc_worker.mlx_backend import studio_model_files
    weights = tmp_path / "becruily_guitar.safetensors"
    config = tmp_path / "becruily_guitar.yaml"
    weights.touch()
    config.touch()
    def offline(*args):
        raise AssertionError("Unexpected download")
    name, kind, _, model_path, yaml = studio_model_files(tmp_path, "becruily_guitar.ckpt", offline)
    assert (name, kind, model_path, yaml) == ("becruily_guitar.ckpt", "MDXC", str(weights), str(config))


def test_probe_reports_mlx_unavailable_when_the_separator_cannot_be_imported(monkeypatch):
    import sys
    from gc_worker import mlx_backend

    monkeypatch.setitem(sys.modules, "mlx_audio_separator", None)
    status = mlx_backend.probe("auto")
    assert status.name == "mlx" and not status.available
    assert status.device == "unavailable" and status.devices == ()
    assert "mlx_audio_separator" in status.error
    assert status.capabilities == frozenset()


def test_probe_rejects_cuda_for_mlx():
    import pytest
    from gc_worker import mlx_backend

    pytest.importorskip("mlx_audio_separator")
    status = mlx_backend.probe("cuda")
    assert not status.available and "cuda" in status.error


def test_probe_reports_device_version_and_transcription_capability():
    import pytest
    from gc_worker import mlx_backend

    pytest.importorskip("mlx_audio_separator")
    status = mlx_backend.probe("auto")
    assert status.available and status.name == "mlx"
    assert status.device == mlx_backend.mlx_device_name()
    assert "cpu:0" in status.devices and status.device in status.devices
    assert status.separator_version == "0.1.20"
    assert "transcription" in status.capabilities
    assert mlx_backend.probe("cpu").device == "cpu:0"


def test_transcription_capability_needs_the_stt_library(monkeypatch):
    import sys
    import pytest
    from gc_worker import mlx_backend

    pytest.importorskip("mlx_audio_separator")
    monkeypatch.setitem(sys.modules, "mlx_audio", None)
    assert "transcription" not in mlx_backend.probe("auto").capabilities


def test_create_on_cpu_makes_cpu_the_default_mlx_device(tmp_path):
    import pytest
    from gc_worker import mlx_backend

    mx = pytest.importorskip("mlx.core")
    pytest.importorskip("mlx_audio_separator")
    original = mx.default_device()
    try:
        status = mlx_backend.probe("cpu")
        backend = mlx_backend.create(tmp_path, status)
        assert (backend.name, backend.device) == ("mlx", "cpu:0")
        assert backend.capabilities == status.capabilities
        assert mlx_backend.mlx_device_name() == "cpu:0"
    finally:
        mx.set_default_device(original)


def test_create_with_auto_keeps_the_default_device(tmp_path):
    import pytest
    from gc_worker import mlx_backend

    pytest.importorskip("mlx_audio_separator")
    before = mlx_backend.mlx_device_name()
    backend = mlx_backend.create(tmp_path, mlx_backend.probe("auto"))
    assert backend.device == before == mlx_backend.mlx_device_name()
