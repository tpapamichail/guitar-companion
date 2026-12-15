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
