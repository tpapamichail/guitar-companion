import os

from gc_worker.mlx_backend import MLXBackend


def test_backend_keeps_converted_demucs_weights_inside_model_dir(tmp_path, monkeypatch):
    monkeypatch.delenv("MLX_AUDIO_SEPARATOR_DEMUCS_CACHE_DIR", raising=False)
    monkeypatch.delenv("MLX_AUDIO_SEPARATOR_NO_LEGACY_CACHE", raising=False)
    MLXBackend(tmp_path)
    assert os.environ["MLX_AUDIO_SEPARATOR_DEMUCS_CACHE_DIR"] == str(tmp_path / "demucs-mlx")
    # Never adopt models from a cache outside the app's model folder.
    assert os.environ["MLX_AUDIO_SEPARATOR_NO_LEGACY_CACHE"] == "1"
