#!/usr/bin/env python3
"""Checks a packaged JUCE app and its embedded worker without downloading models.

    scripts/test-release-juce.py <package> [--forbid <path>]...

<package> is the macOS "Guitar Companion.app", the Windows install directory or
the Linux AppDir (an extracted AppImage). Checks (port of test-release.py):
no build-machine paths, no symlinks leaving the package, no bytecode, the main
binary links nothing outside the system (macOS), and the worker answers
`hello` and `list_models` from a relocated copy of the runtime with an empty
environment. macOS checks the MLX default and the torch-cpu backend, and the
ad-hoc signature.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHUNK = 1 << 24


def current_platform() -> str:
    if sys.platform == "darwin":
        return "macos"
    if sys.platform == "win32":
        return "windows"
    return "linux"


def files_containing(root: Path, needles: list[bytes]) -> list[Path]:
    """Regular files under root whose bytes contain any needle."""
    overlap = max(len(n) for n in needles) - 1
    hits = []
    for path in sorted(root.rglob("*")):
        if path.is_symlink() or not path.is_file():
            continue
        with path.open("rb") as stream:
            tail = b""
            while chunk := stream.read(CHUNK):
                data = tail + chunk
                if any(needle in data for needle in needles):
                    hits.append(path)
                    break
                tail = data[-overlap:] if overlap else b""
    return hits


def external_symlinks(root: Path) -> list[Path]:
    resolved_root = root.resolve()
    return [link for link in sorted(root.rglob("*"))
            if link.is_symlink() and not link.resolve().is_relative_to(resolved_root)]


def bytecode_files(root: Path) -> list[Path]:
    return sorted(root.rglob("*.pyc"))


def check_worker_replies(hello: dict, models: dict, expected_backend: str) -> list[str]:
    problems = []
    if hello.get("protocol") != 1:
        problems.append(f"protocol {hello.get('protocol')!r} instead of 1")
    if hello.get("backend") != expected_backend:
        problems.append(f"backend {hello.get('backend')!r} instead of {expected_backend!r}")
    if not any(model.get("available") for model in models.get("models", [])):
        problems.append("no available model")
    return problems


# --- package layout -------------------------------------------------------------

def runtime_base(package: Path, platform: str) -> Path:
    """Where WorkerLocator looks for worker/ (plan §4.6)."""
    if platform == "macos":
        return package / "Contents/Resources"
    if platform == "linux":
        return package / "usr/lib/guitar-companion"
    return package


def embedded_python(worker: Path, platform: str) -> Path:
    return worker / "python/python.exe" if platform == "windows" else worker / "python/bin/python3"


def worker_environment(home: str, platform: str) -> dict:
    env = {"HOME": home, "HF_HUB_DISABLE_TELEMETRY": "1", "PYTHONUNBUFFERED": "1"}
    if platform == "windows":
        root = os.environ.get("SYSTEMROOT", r"C:\Windows")
        env.update(SYSTEMROOT=root, WINDIR=root, USERPROFILE=home, APPDATA=home, LOCALAPPDATA=home,
                   PATH=f"{root}\\System32;{root}")
    else:
        env["PATH"] = "/usr/bin:/bin"
    return env


def ask_worker(python: Path, platform: str, home: Path, backend: str | None) -> tuple[dict, dict]:
    argv = [str(python), "-I", "-B"]
    if platform == "windows":
        argv += ["-X", "utf8"]
    argv += ["-m", "gc_worker", "--model-dir", str(home / "Models")]
    if backend:
        argv += ["--backend", backend, "--device", "cpu"]
    reply = subprocess.run(argv, env=worker_environment(str(home), platform), cwd=home,
                           input='{"type":"hello","id":"h"}\n{"type":"list_models","id":"l"}\n'
                                 '{"type":"shutdown","id":"s"}\n',
                           text=True, encoding="utf-8", capture_output=True, timeout=300)
    lines = [json.loads(line) for line in reply.stdout.splitlines() if line.startswith("{")]
    replies = {line.get("type"): line for line in lines}
    if "hello" not in replies or "models" not in replies:
        raise SystemExit(f"worker did not answer (exit {reply.returncode}):\n{reply.stdout}\n{reply.stderr}")
    return replies["hello"], replies["models"]


def main_binary(package: Path, platform: str) -> Path:
    if platform == "macos":
        return package / "Contents/MacOS/Guitar Companion"
    if platform == "windows":
        return package / "Guitar Companion.exe"
    return package / "usr/bin/guitar-companion"


def build_paths(extra: list[str]) -> list[bytes]:
    """Paths of the build machine that must not end up in the package."""
    paths = {str(ROOT), *extra}
    for query in (["uv", "python", "dir"], ["uv", "cache", "dir"]):
        if found := subprocess.run(query, capture_output=True, text=True).stdout.strip():
            paths.add(found)
    if not os.environ.get("GITHUB_ACTIONS"):
        # Hosted runners share their home path with wheels built on other runners.
        paths.add(str(Path.home()))
    needles = set()
    for path in paths:
        needles.update({path.encode(), path.replace("\\", "/").encode()})
    return sorted(needles)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("package", type=Path)
    parser.add_argument("--forbid", action="append", default=[], help="another build path to look for")
    args = parser.parse_args()
    platform = current_platform()
    package: Path = args.package.resolve()
    worker = runtime_base(package, platform) / "worker"
    failures = []

    binary = main_binary(package, platform)
    assert binary.is_file(), f"missing main binary {binary}"
    python = embedded_python(worker, platform)
    assert python.is_file() and python.resolve().is_relative_to(worker), f"missing embedded worker {python}"
    assert (worker / "runtime-id.txt").is_file(), "missing runtime-id.txt"
    if platform != "macos":
        for name in ("uv.exe" if platform == "windows" else "uv", "torch-cuda.txt", "torch-cpu.txt"):
            assert (worker / name).is_file(), f"missing {name} (Install GPU support)"

    failures += [f"external symlink: {p}" for p in external_symlinks(package)]
    failures += [f"bytecode: {p}" for p in bytecode_files(package)]
    failures += [f"build path in {p}" for p in files_containing(package, build_paths(args.forbid))]
    if platform == "macos":
        linked = subprocess.run(["otool", "-L", binary], capture_output=True, text=True, check=True).stdout
        for line in linked.splitlines()[1:]:
            library = line.strip().split(" (")[0]
            if not library.startswith(("/System/", "/usr/lib/", "@rpath/", "@executable_path/", "@loader_path/")):
                failures.append(f"main binary links {library}")

    with tempfile.TemporaryDirectory() as temporary:
        relocated = Path(temporary) / "moved" / "worker"
        shutil.copytree(worker, relocated, symlinks=True)
        home = Path(temporary) / "home"
        home.mkdir()
        checks = [("mlx", None), ("torch", "torch")] if platform == "macos" else [("torch", None)]
        for expected, backend in checks:
            hello, models = ask_worker(embedded_python(relocated, platform), platform, home, backend)
            problems = check_worker_replies(hello, models, expected)
            failures += [f"worker ({expected}): {p}" for p in problems]
            print("hello:", json.dumps(hello))
            print("models:", sorted(m["id"] for m in models["models"] if m.get("available")))
        if bytecode_files(relocated):
            failures.append("the worker wrote bytecode into its runtime")

    if platform == "macos":
        verified = subprocess.run(["codesign", "--verify", "--deep", "--strict", package],
                                  capture_output=True, text=True)
        if verified.returncode != 0:
            failures.append(f"codesign: {verified.stderr.strip()}")

    for failure in failures:
        print("FAIL", failure)
    if failures:
        return 1
    print(f"Verified self-contained package: {package}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
