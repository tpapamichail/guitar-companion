"""Unit tests for the packaging helpers (no network, no real runtime).

    uv run --no-project --with pytest python -m pytest -q app/packaging/tests
"""
import importlib.util
import os
import sys
from pathlib import Path

import pytest

SCRIPTS = Path(__file__).resolve().parents[3] / "scripts"


def load(name: str):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), SCRIPTS / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


bundle = load("bundle-worker")
release = load("test-release-juce")


# --- bundle-worker.py -------------------------------------------------------

def test_extras_ship_torch_cpu_everywhere_and_the_converter_with_mlx_on_macos():
    assert bundle.extras_for("macos") == ["convert", "torch-cpu"]
    assert bundle.extras_for("windows") == ["torch-cpu"]
    assert bundle.extras_for("linux") == ["torch-cpu"]


def test_torch_cpu_wheels_come_from_the_pytorch_cpu_index_off_macos():
    assert bundle.index_arguments("macos") == []
    for platform in ("windows", "linux"):
        assert bundle.index_arguments(platform) == [
            "--extra-index-url", "https://download.pytorch.org/whl/cpu",
            "--index-strategy", "unsafe-best-match"]


def test_runtime_layout_per_platform(tmp_path):
    assert bundle.python_executable(tmp_path, "windows") == tmp_path / "python.exe"
    assert bundle.python_executable(tmp_path, "linux") == tmp_path / "bin/python3"
    assert bundle.python_executable(tmp_path, "macos") == tmp_path / "bin/python3"
    assert bundle.stdlib_dir(tmp_path, "windows") == tmp_path / "Lib"
    assert bundle.stdlib_dir(tmp_path, "linux") == tmp_path / "lib/python3.12"
    assert bundle.uv_name("windows") == "uv.exe"
    assert bundle.uv_name("linux") == "uv"


def test_the_gpu_install_files_ship_on_windows_and_linux_only():
    assert bundle.ships_gpu_install("windows") and bundle.ships_gpu_install("linux")
    assert not bundle.ships_gpu_install("macos")


@pytest.mark.parametrize("relative, excluded", [
    ("lib/python3.12/test/test_os.py", True),
    ("lib/python3.12/idlelib/idle.py", True),
    ("lib/python3.12/tkinter/__init__.py", True),
    ("lib/python3.12/turtledemo/x.py", True),
    ("lib/python3.12/site-packages/pip/__init__.py", True),
    ("lib/python3.12/json/__pycache__/x.cpython-312.pyc", True),
    ("lib/python3.12/EXTERNALLY-MANAGED", True),
    ("lib/tcl8.6/init.tcl", True),
    ("lib/tk8.6/tk.tcl", True),
    ("lib/itcl4.2.4/x", True),
    ("lib/thread2.8.9/x", True),
    ("lib/pkgconfig/python3.pc", True),
    ("include/python3.12/Python.h", True),
    ("Lib/test/test_os.py", True),
    ("Lib/site-packages/README.txt", True),
    ("Lib/EXTERNALLY-MANAGED", True),
    ("tcl/tcl8.6/init.tcl", True),
    ("Scripts/pip.exe", True),
    ("lib/python3.12/json/__init__.py", False),
    ("lib/libpython3.12.dylib", False),
    ("Lib/json/__init__.py", False),
    ("DLLs/_ssl.pyd", False),
    ("python.exe", False),
    ("bin/python3.12", False),
])
def test_the_copied_interpreter_leaves_out_tests_gui_toolkits_headers_and_packages(relative, excluded):
    assert bundle.is_excluded(relative) is excluded


def test_sysconfig_paths_follow_the_relocated_interpreter():
    text = "build_time_vars = {'BINDIR': '/home/me/.local/share/uv/python/cpython/bin',\n 'LIBDIR': '/home/me/.local/share/uv/python/cpython/lib'}\n"
    relocated = bundle.relocate_sysconfig(text, "/home/me/.local/share/uv/python/cpython")
    assert "/home/me" not in relocated
    assert relocated.startswith("import sys\n")
    namespace = {}
    exec(relocated, namespace)
    assert namespace["build_time_vars"]["BINDIR"] == sys.base_prefix + "/bin"


def test_the_worker_install_drops_its_local_source_url():
    record = ("gc_worker/__init__.py,sha256=abc,10\n"
              "gc_worker-0.1.0.dist-info/direct_url.json,sha256=def,99\n"
              "gc_worker-0.1.0.dist-info/RECORD,,\n")
    assert bundle.drop_direct_url(record) == ("gc_worker/__init__.py,sha256=abc,10\n"
                                              "gc_worker-0.1.0.dist-info/RECORD,,\n")


def test_the_runtime_id_changes_with_the_requirements_and_the_worker_sources(tmp_path):
    source = tmp_path / "gc_worker"
    source.mkdir()
    (source / "server.py").write_text("a")
    first = bundle.runtime_id("torch==1\n", source)
    assert first == bundle.runtime_id("torch==1\n", source)
    assert len(first) == 64
    assert first != bundle.runtime_id("torch==2\n", source)
    (source / "server.py").write_text("b")
    assert first != bundle.runtime_id("torch==1\n", source)
    (source / "__pycache__").mkdir()
    (source / "__pycache__/server.cpython-312.pyc").write_bytes(b"x")
    assert bundle.runtime_id("torch==1\n", source) == bundle.runtime_id("torch==1\n", source)


def test_record_hashes_are_refreshed_only_for_the_rewritten_files(tmp_path):
    import base64, hashlib
    (tmp_path / "pkg").mkdir()
    (tmp_path / "pkg/ext.so").write_bytes(b"stripped")
    (tmp_path / "pkg/other.so").write_bytes(b"changed but not by us")
    record = ("pkg/ext.so,sha256=old,99\n"
              "pkg/other.so,sha256=old,99\n"
              "pkg-1.0.dist-info/RECORD,,\n")
    digest = base64.urlsafe_b64encode(hashlib.sha256(b"stripped").digest()).decode().rstrip("=")
    assert bundle.refresh_record(record, tmp_path, {tmp_path / "pkg/ext.so"}) == (
        f"pkg/ext.so,sha256={digest},8\n"
        "pkg/other.so,sha256=old,99\n"
        "pkg-1.0.dist-info/RECORD,,\n")


def test_extensions_holding_build_paths_are_found(tmp_path):
    (tmp_path / "a").mkdir()
    (tmp_path / "a/clean.so").write_bytes(b"\xcf\xfa\xed\xfe clean")
    (tmp_path / "a/built.cpython-312-darwin.so").write_bytes(b"\xcf\xfa\xed\xfe /cache/uv/sdists/x.o")
    (tmp_path / "a/notes.txt").write_bytes(b"/cache/uv/sdists")
    assert bundle.extensions_containing(tmp_path, [b"/cache/uv"]) == [tmp_path / "a/built.cpython-312-darwin.so"]


# --- test-release-juce.py ---------------------------------------------------

def test_build_paths_are_found_in_text_and_binaries(tmp_path):
    (tmp_path / "ok.so").write_bytes(b"\x7fELF relocatable")
    (tmp_path / "bad.so").write_bytes(b"\x00/Users/builder/projects/x\x00")
    (tmp_path / "sub").mkdir()
    (tmp_path / "sub/config.py").write_text("PREFIX = '/Users/builder/.local/share/uv'")
    hits = release.files_containing(tmp_path, [b"/Users/builder"])
    assert sorted(p.relative_to(tmp_path).as_posix() for p in hits) == ["bad.so", "sub/config.py"]


@pytest.mark.skipif(os.name == "nt", reason="symlinks need privileges on Windows")
def test_symlinks_must_stay_inside_the_package(tmp_path):
    inside = tmp_path / "pkg"
    (inside / "lib").mkdir(parents=True)
    (inside / "lib/real").write_text("x")
    (inside / "lib/alias").symlink_to("real")
    assert release.external_symlinks(inside) == []
    (inside / "lib/escape").symlink_to(tmp_path)
    assert release.external_symlinks(inside) == [inside / "lib/escape"]


def test_bytecode_is_reported(tmp_path):
    (tmp_path / "a/__pycache__").mkdir(parents=True)
    assert release.bytecode_files(tmp_path) == []
    (tmp_path / "a/__pycache__/m.cpython-312.pyc").write_bytes(b"x")
    assert release.bytecode_files(tmp_path) == [tmp_path / "a/__pycache__/m.cpython-312.pyc"]


def test_worker_replies_are_checked_for_protocol_backend_and_models():
    hello = {"type": "hello", "protocol": 1, "backend": "torch", "device": "cpu"}
    models = {"type": "list_models", "models": [{"mode": "vocals", "available": True}]}
    assert release.check_worker_replies(hello, models, expected_backend="torch") == []
    problems = release.check_worker_replies({**hello, "protocol": 2}, {"models": []}, expected_backend="mlx")
    assert len(problems) == 3


# --- Windows installer languages ----------------------------------------------

WINDOWS = Path(__file__).resolve().parents[1] / "windows"


def test_the_windows_installer_offers_greek_and_picks_it_from_the_windows_language():
    script = (WINDOWS / "GuitarCompanion.iss").read_text(encoding="utf-8")
    assert 'Name: "en"; MessagesFile: "compiler:Default.isl"' in script
    assert 'Name: "el"; MessagesFile: "Greek.isl"' in script
    # No language dialog when the Windows UI language matches a translation.
    assert "ShowLanguageDialog=auto" in script
    assert "LanguageDetectionMethod=uilanguage" in script


def test_the_greek_translation_is_the_pinned_upstream_file():
    import hashlib
    import re
    script = (WINDOWS / "GuitarCompanion.iss").read_text(encoding="utf-8")
    pinned = re.search(r"Greek\.isl SHA-256: ([0-9a-f]{64})", script)
    assert pinned, "the .iss records the SHA-256 of Greek.isl"
    data = (WINDOWS / "Greek.isl").read_bytes()
    assert hashlib.sha256(data).hexdigest() == pinned.group(1)
    assert b"LanguageID=$0408" in data
    assert b"\r\n" not in data  # stored byte for byte (.gitattributes: -text)
