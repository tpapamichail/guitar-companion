"""Backend selection: flags, platform preference, probes and the fallback."""

import sys
from types import SimpleNamespace

import pytest

from gc_worker import backends
from gc_worker.backends import BackendStatus, UnavailableBackend, preference, probe, select
from gc_worker.progress import CancelToken


def status(name, available=True, device="cpu", capabilities=(), error=None):
    return BackendStatus(name=name, available=available, device=device if available else "unavailable",
                         devices=(device,) if available else (), capabilities=frozenset(capabilities),
                         error=error)


def fake_module(name, available=True, capabilities=()):
    created = []

    def create(model_dir, st):
        backend = SimpleNamespace(name=st.name, device=st.device, capabilities=st.capabilities,
                                  model_dir=model_dir)
        created.append(backend)
        return backend

    return SimpleNamespace(
        probe=lambda device: status(name, available, error=None if available else f"{name} missing",
                                    capabilities=capabilities),
        create=create, created=created)


@pytest.mark.parametrize("system, machine, expected", [
    ("darwin", "arm64", ("mlx", "torch")),
    ("darwin", "x86_64", ("torch",)),
    ("linux", "x86_64", ("torch",)),
    ("win32", "AMD64", ("torch",)),
])
def test_auto_prefers_mlx_only_on_apple_silicon(system, machine, expected):
    assert preference("auto", system, machine) == expected


@pytest.mark.parametrize("name", ["mlx", "torch"])
def test_explicit_backend_is_the_only_candidate(name):
    assert preference(name, "linux", "x86_64") == (name,)


def test_unknown_backend_name_is_rejected():
    with pytest.raises(ValueError):
        preference("onnx", "linux", "x86_64")


def test_select_uses_first_available_backend(tmp_path):
    modules = {"mlx": fake_module("mlx", capabilities={"transcription"}), "torch": fake_module("torch")}
    st, backend = select("auto", "auto", tmp_path, order=("mlx", "torch"), modules=modules)
    assert st.name == "mlx" and st.available
    assert backend is modules["mlx"].created[0]
    assert backend.model_dir == tmp_path
    assert modules["torch"].created == []


def test_select_falls_back_to_next_available_backend(tmp_path):
    modules = {"mlx": fake_module("mlx", available=False), "torch": fake_module("torch")}
    st, backend = select("auto", "auto", tmp_path, order=("mlx", "torch"), modules=modules)
    assert st.name == "torch" and st.available
    assert backend.name == "torch"


def test_select_without_any_backend_still_starts_with_an_unavailable_one(tmp_path):
    modules = {"mlx": fake_module("mlx", available=False), "torch": fake_module("torch", available=False)}
    st, backend = select("auto", "auto", tmp_path, order=("mlx", "torch"), modules=modules)
    # The preferred backend is reported, with every reason it was skipped.
    assert st.name == "mlx" and not st.available and st.device == "unavailable"
    assert "mlx missing" in st.error and "torch missing" in st.error
    assert isinstance(backend, UnavailableBackend)
    assert backend.name == "mlx" and backend.capabilities == frozenset()
    with pytest.raises(RuntimeError, match="mlx missing"):
        backend.load("x", lambda *_: None, CancelToken())
    with pytest.raises(RuntimeError):
        backend.separate("/a.wav", "/o", {}, lambda *_: None, CancelToken())
    with pytest.raises(RuntimeError):
        backend.decode_mix("/a.wav")
    backend.unload()


def test_select_passes_the_requested_device_to_the_probe(tmp_path):
    seen = []
    module = fake_module("torch")
    module.probe = lambda device: seen.append(device) or status("torch")
    select("torch", "cpu", tmp_path, modules={"torch": module})
    assert seen == ["cpu"]


def test_unknown_device_is_rejected(tmp_path):
    with pytest.raises(ValueError):
        select("auto", "tpu", tmp_path, modules={})


def test_probe_reports_a_backend_module_that_cannot_be_imported(monkeypatch):
    monkeypatch.setitem(sys.modules, "gc_worker.torch_backend", None)
    st = probe("torch", "auto")
    assert st.name == "torch" and not st.available and st.device == "unavailable"
    assert st.devices == () and st.capabilities == frozenset()
    assert "torch" in st.error


def test_probe_reports_a_crashing_backend_probe(monkeypatch):
    def boom(device):
        raise OSError("driver missing")

    monkeypatch.setitem(sys.modules, "gc_worker.torch_backend", SimpleNamespace(probe=boom))
    st = probe("torch", "auto")
    assert not st.available and "driver missing" in st.error


def test_hello_fields_of_an_available_backend():
    st = BackendStatus(name="mlx", available=True, device="gpu:0", devices=("gpu:0", "cpu:0"),
                       capabilities=frozenset({"transcription"}), separator_version="0.1.20")
    assert st.hello_fields() == {
        "backend": "mlx", "device": "gpu:0", "devices": ["gpu:0", "cpu:0"],
        "mlx_device": "gpu:0", "transcription": True, "separator_version": "0.1.20",
    }


def test_hello_fields_keep_mlx_device_for_old_clients_on_other_backends():
    st = BackendStatus(name="torch", available=True, device="cuda:0", devices=("cpu", "cuda:0"))
    fields = st.hello_fields()
    assert fields["mlx_device"] == "unavailable"
    assert fields["transcription"] is False
    assert "startup_error" not in fields and "separator_version" not in fields


def test_hello_fields_of_an_unavailable_backend_report_the_startup_error():
    st = BackendStatus.unavailable("torch", "torch backend not installed")
    fields = st.hello_fields()
    assert fields["device"] == "unavailable" and fields["devices"] == []
    assert fields["startup_error"] == "torch backend not installed"
    assert fields["transcription"] is False


def test_backend_flags_are_the_documented_choices():
    assert backends.BACKENDS == ("mlx", "torch")
    assert backends.DEVICES == ("auto", "cpu", "cuda")
