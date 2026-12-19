import pytest

from gc_worker.catalog import CATALOG, find_model, is_installed, model_entries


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


def test_catalog_contains_six_stem_guitar_model():
    m = find_model("bs-roformer-sw")
    assert m.filename == "BS-Roformer-SW.ckpt"
    assert m.mode == "band6"
    assert m.stems == ("vocals", "drums", "bass", "guitar", "piano", "other")
    assert m.requires_conversion is True


def test_checkpoint_model_counts_as_installed_only_after_conversion(tmp_path):
    (tmp_path / "BS-Roformer-SW.ckpt").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=True)}
    assert entries["bs-roformer-sw"]["installed"] is False
    (tmp_path / "BS-Roformer-SW.safetensors").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=True)}
    assert entries["bs-roformer-sw"]["installed"] is True


def test_conversion_model_is_unavailable_without_converter(tmp_path):
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=False)}
    assert entries["bs-roformer-sw"]["available"] is False
    assert entries["zfturbo-vocals-v1"]["available"] is True


def test_converted_model_is_available_even_without_converter(tmp_path):
    (tmp_path / "BS-Roformer-SW.safetensors").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=False)}
    assert entries["bs-roformer-sw"]["available"] is True


def test_catalog_offers_four_stem_models_as_fast_and_max_tiers():
    fast, best = find_model("htdemucs"), find_model("htdemucs-ft")
    for m in (fast, best):
        assert m.mode == "band4"
        assert m.stems == ("vocals", "drums", "bass", "other")
        assert m.requires_conversion is True
    assert fast.filename == "htdemucs.yaml" and fast.quality_tiers == ("fast",)
    assert best.filename == "htdemucs_ft.yaml" and best.quality_tiers == ("max",)


def test_demucs_models_are_installed_once_converted_into_model_dir(tmp_path):
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=True)}
    assert entries["htdemucs-ft"]["installed"] is False
    (tmp_path / "demucs-mlx").mkdir()
    (tmp_path / "demucs-mlx" / "htdemucs_ft.safetensors").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=True)}
    assert entries["htdemucs-ft"]["installed"] is True
    assert entries["htdemucs"]["installed"] is False


def test_each_mode_tier_pair_maps_to_one_model():
    pairs = [(m.mode, t) for m in CATALOG for t in m.quality_tiers]
    assert len(pairs) == len(set(pairs))


def test_vocals_max_tier_uses_six_stem_sw_model_mixed_to_two_stems():
    vocals = [m for m in CATALOG if m.mode == "vocals" and "max" in m.quality_tiers]
    assert len(vocals) == 1
    spec = vocals[0]
    assert spec.filename == "BS-Roformer-SW.ckpt"
    assert spec.stems == ("vocals", "instrumental")
    assert spec.model_stems == ("vocals", "drums", "bass", "guitar", "piano", "other")
    assert spec.mixdowns == (("instrumental", ("drums", "bass", "guitar", "piano", "other")),)
    assert spec.installed_globs == find_model("bs-roformer-sw").installed_globs
    assert spec.requires_conversion is True


def test_plain_models_write_exactly_their_stems():
    spec = find_model("zfturbo-vocals-v1")
    assert spec.model_stems == spec.stems
    assert spec.mixdowns == ()


def test_catalogs_exist_per_backend_and_default_to_mlx():
    from gc_worker.catalog import CATALOGS
    assert set(CATALOGS) == {"mlx", "torch"}
    assert CATALOG is CATALOGS["mlx"]
    assert find_model("zfturbo-vocals-v1") is find_model("zfturbo-vocals-v1", "mlx")


def test_shared_ids_mean_identical_stems_on_every_backend():
    # SeparationRecord.modelID must mean the same stems whatever produced it.
    from gc_worker.catalog import CATALOGS
    mlx = {m.id: m for m in CATALOGS["mlx"]}
    for m in CATALOGS["torch"]:
        assert m.id in mlx, f"{m.id} needs a new id or an MLX twin"
        twin = mlx[m.id]
        assert (m.mode, m.stems, m.model_stems, m.mixdowns) == \
            (twin.mode, twin.stems, twin.model_stems, twin.mixdowns)


def test_only_mlx_models_require_conversion():
    from gc_worker.catalog import CATALOGS
    assert CATALOGS["torch"]
    assert not any(m.requires_conversion for m in CATALOGS["torch"])


def test_each_mode_tier_pair_maps_to_one_model_per_backend():
    from gc_worker.catalog import CATALOGS
    for catalog in CATALOGS.values():
        pairs = [(m.mode, t) for m in catalog for t in m.quality_tiers]
        assert len(pairs) == len(set(pairs))


def test_find_model_is_scoped_to_the_backend():
    assert find_model("zfturbo-vocals-v1", "torch") is None
    assert find_model("htdemucs", "torch") is not find_model("htdemucs", "mlx")
    assert find_model("htdemucs", "unknown-backend") is None


def test_model_entries_list_the_backend_catalog(tmp_path):
    from gc_worker.catalog import CATALOGS
    entries = model_entries(tmp_path, converter_available=False, backend="torch")
    assert [e["id"] for e in entries] == [m.id for m in CATALOGS["torch"]]
    assert all(e["available"] and not e["requires_conversion"] for e in entries)


def test_models_of_an_unavailable_backend_are_listed_as_unavailable(tmp_path):
    (tmp_path / "mel-roformer-zfturbo-vocals-v1-mlx").mkdir()
    (tmp_path / "mel-roformer-zfturbo-vocals-v1-mlx" / "model.safetensors").write_bytes(b"x")
    entries = {e["id"]: e for e in model_entries(tmp_path, converter_available=True,
                                                 backend_available=False)}
    assert entries["zfturbo-vocals-v1"]["installed"] is True
    assert not any(e["available"] for e in entries.values())


# Verified against audio-separator 0.49.1 (Separator.list_supported_model_files):
# the files each model downloads into the model dir.
TORCH_FILES = {
    "bs-roformer-sw": ("BS-Roformer-SW.ckpt", ("BS-Roformer-SW.ckpt", "BS-Roformer-SW.yaml")),
    "bs-roformer-sw-vocals": ("BS-Roformer-SW.ckpt", ("BS-Roformer-SW.ckpt", "BS-Roformer-SW.yaml")),
    "htdemucs": ("htdemucs.yaml", ("htdemucs.yaml", "955717e8-8726e21a.th")),
    "htdemucs-ft": ("htdemucs_ft.yaml", ("htdemucs_ft.yaml", "f7e0c4bc-ba3fe64a.th", "d12395a8-e57c48e6.th",
                                         "92cfc3b6-ef3bcb9c.th", "04573f0d-f3cf25b2.th")),
}


@pytest.mark.parametrize("model_id", sorted(TORCH_FILES))
def test_torch_models_use_the_verified_library_files(model_id):
    filename, files = TORCH_FILES[model_id]
    spec = find_model(model_id, "torch")
    assert spec.filename == filename
    assert sorted(spec.installed_globs) == sorted(files)


def test_torch_offers_studio_only_where_every_pass_loads():
    # Becruily guitar does not load in audio-separator 0.49.1 (its MelBand
    # mask estimator ignores mlp_expansion_factor), so six-stem Studio is MLX-only.
    from gc_worker.catalog import CATALOGS
    studio = {m.id: m for m in CATALOGS["torch"] if m.passes}
    assert sorted(studio) == ["studio-band4", "studio-vocals"]
    for spec in studio.values():
        assert spec.stems == find_model(spec.id).stems
        assert all(find_model(p.id, "torch") is p or p.id == "kim" for p in spec.passes)
        assert not any(p.requires_conversion for p in spec.passes)
    kim = studio["studio-vocals"].passes[1]
    assert (kim.filename, sorted(kim.installed_globs)) == \
        ("vocals_mel_band_roformer.ckpt", ["vocals_mel_band_roformer.ckpt", "vocals_mel_band_roformer.yaml"])


def test_torch_studio_is_installed_when_its_library_files_are_present(tmp_path):
    spec = find_model("studio-band4", "torch")
    for name in {n for p in spec.passes for n in p.installed_globs}:
        (tmp_path / name).write_bytes(b"x")
    assert is_installed(spec, tmp_path)
    assert model_entries(tmp_path, converter_available=False, backend="torch")[-1]["approx_download_mb"] == 0
