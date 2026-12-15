from gc_worker.catalog import CATALOG, find_model, model_entries


def test_catalog_contains_mlx_native_vocal_model():
    m = find_model("zfturbo-vocals-v1")
    assert m is not None
    assert m.filename == "mel-roformer-zfturbo-vocals-v1-mlx"
    assert m.stems == ("vocals", "instrumental")
    assert m.mode == "vocals"


def test_unknown_model_returns_none():
    assert find_model("does-not-exist") is None


def test_model_entries_report_install_state(tmp_path):
    (tmp_path / "mel-roformer-zfturbo-vocals-v1-mlx").mkdir()
    (tmp_path / "mel-roformer-zfturbo-vocals-v1-mlx" / "model.safetensors").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path)}
    assert entries["zfturbo-vocals-v1"]["installed"] is True
    assert entries["zfturbo-vocals-v1"]["stems"] == ["vocals", "instrumental"]


def test_model_entries_not_installed_in_empty_dir(tmp_path):
    entries = {e["id"]: e for e in model_entries(tmp_path)}
    assert entries["zfturbo-vocals-v1"]["installed"] is False


def test_catalog_ids_unique():
    ids = [m.id for m in CATALOG]
    assert len(ids) == len(set(ids))


def test_single_model_does_not_claim_multiple_quality_tiers():
    # One model cannot honestly offer fast/balanced/max presets on its own.
    assert find_model("zfturbo-vocals-v1").quality_tiers == ("balanced",)
