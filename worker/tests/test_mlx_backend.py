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
