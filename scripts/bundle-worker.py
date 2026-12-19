#!/usr/bin/env python3
"""Builds the self-contained, relocatable worker runtime of the JUCE app.

    scripts/bundle-worker.py <worker-dir>

Layout of <worker-dir> (plan §4.6, ARCHITECTURE decision 25):

    python/            CPython 3.12 from python-build-standalone, as installed by uv
                       (bin/python3 on macOS/Linux, python.exe on Windows) with the
                       locked, hash-checked dependencies and gc_worker
    runtime-id.txt     hash of the requirements and the worker sources
    uv[.exe]           Windows/Linux: the uv that installs "GPU support"
    torch-cuda.txt     Windows/Linux: hash-locked CUDA requirements (GPU support)
    torch-cpu.txt      Windows/Linux: hash-locked CPU requirements (undo)

Dependencies: torch-cpu everywhere; on macOS arm64 also MLX and the converter
extra (MLX is the default backend there). The cross-platform replacement of
scripts/bundle-worker.sh (which stays for the Swift app).
"""
import argparse
import base64
import csv
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORKER = ROOT / "worker"
PYTHON_VERSION = "3.12"
CPU_INDEX = "https://download.pytorch.org/whl/cpu"


def current_platform() -> str:
    if sys.platform == "darwin":
        return "macos"
    if sys.platform == "win32":
        return "windows"
    return "linux"


def extras_for(platform: str) -> list[str]:
    """torch-cpu everywhere; on macOS also the converter (MLX 4/6-stem models)."""
    return ["convert", "torch-cpu"] if platform == "macos" else ["torch-cpu"]


def index_arguments(platform: str) -> list[str]:
    """Off macOS the CPU torch wheels come from the PyTorch index (the hashes pin them)."""
    if platform == "macos":
        return []
    return ["--extra-index-url", CPU_INDEX, "--index-strategy", "unsafe-best-match"]


def python_executable(runtime: Path, platform: str) -> Path:
    return runtime / "python.exe" if platform == "windows" else runtime / "bin/python3"


def stdlib_dir(runtime: Path, platform: str) -> Path:
    return runtime / "Lib" if platform == "windows" else runtime / f"lib/python{PYTHON_VERSION}"


def uv_name(platform: str) -> str:
    return "uv.exe" if platform == "windows" else "uv"


def ships_gpu_install(platform: str) -> bool:
    """CUDA wheels exist for x64 Windows and Linux; MLX serves Apple Silicon."""
    return platform in ("windows", "linux")


_EXCLUDED = [re.compile(pattern) for pattern in (
    r"(^|/)__pycache__(/|$)",
    r"\.pyc$",
    r"(^|/)EXTERNALLY-MANAGED$",  # lets the in-app GPU install use uv pip without overrides
    r"^lib/python3\.\d+/(test|idlelib|tkinter|turtledemo|site-packages)(/|$)",
    r"^Lib/(test|idlelib|tkinter|turtledemo|site-packages)(/|$)",
    r"^lib/(tcl|tk|itcl|thread)[^/]*(/|$)",
    r"^tcl(/|$)",
    r"^lib/pkgconfig(/|$)",
    r"^include(/|$)",
    r"^Scripts(/|$)",
)]


def is_excluded(relative: str) -> bool:
    """Parts of the standalone interpreter the worker never uses (posix path)."""
    return any(pattern.search(relative) for pattern in _EXCLUDED)


_LITERAL = re.compile(r"""(['"])((?:\\.|(?!\1).)*)\1""")


def relocate_sysconfig(text: str, prefix: str) -> str:
    """Replaces the install prefix in every string literal with sys.base_prefix."""
    def fix(match: re.Match) -> str:
        quote, body = match.group(1), match.group(2)
        if prefix not in body:
            return match.group(0)
        return quote + body.replace(prefix, f"{quote} + sys.base_prefix + {quote}") + quote
    return "import sys\n" + _LITERAL.sub(fix, text)


def drop_direct_url(record: str) -> str:
    return "".join(row for row in record.splitlines(True) if "/direct_url.json," not in row)


def runtime_id(requirements: str, worker_source: Path) -> str:
    """Identifies a runtime build: a writable copy is only valid for the same id."""
    digest = hashlib.sha256(requirements.encode())
    for path in sorted(worker_source.rglob("*")):
        relative = path.relative_to(worker_source).as_posix()
        if path.is_file() and not is_excluded(relative):
            digest.update(relative.encode() + b"\0" + path.read_bytes() + b"\0")
    return digest.hexdigest()


EXTENSION_SUFFIXES = (".so", ".dylib", ".pyd", ".dll")


def extensions_containing(root: Path, needles: list[bytes]) -> list[Path]:
    """Native extensions whose bytes hold a build path (sdists built by uv keep
    their object paths in the debug map)."""
    hits = []
    for path in sorted(root.rglob("*")):
        if path.suffix in EXTENSION_SUFFIXES and path.is_file() and not path.is_symlink():
            data = path.read_bytes()
            if any(needle in data for needle in needles):
                hits.append(path)
    return hits


def refresh_record(record: str, site: Path, changed: set[Path]) -> str:
    """Updates the RECORD hash and size of the files we rewrote, only those
    (decision 26: a stale hash elsewhere must still show up)."""
    rows = list(csv.reader(record.splitlines()))
    for row in rows:
        if len(row) >= 3 and row[1].startswith("sha256=") and (site / row[0]) in changed:
            data = (site / row[0]).read_bytes()
            row[1] = "sha256=" + base64.urlsafe_b64encode(hashlib.sha256(data).digest()).decode().rstrip("=")
            row[2] = str(len(data))
    out = io.StringIO()
    csv.writer(out, lineterminator="\n").writerows(rows)
    return out.getvalue()


# --- build steps --------------------------------------------------------------

def run(argv: list, **kwargs) -> subprocess.CompletedProcess:
    print("+", " ".join(str(a) for a in argv), flush=True)
    return subprocess.run([str(a) for a in argv], check=True, **kwargs)


def find_uv() -> Path:
    uv = shutil.which("uv")
    if not uv:
        sys.exit("uv is required: https://docs.astral.sh/uv/")
    return Path(uv).resolve()


def standalone_python(uv: Path, platform: str) -> Path:
    """The root of the python-build-standalone interpreter uv manages."""
    run([uv, "python", "install", "--no-bin", PYTHON_VERSION], stdout=subprocess.DEVNULL)
    found = subprocess.run([str(uv), "python", "find", PYTHON_VERSION, "--managed-python", "--system"],
                           check=True, capture_output=True, text=True).stdout.strip()
    executable = Path(found).resolve()
    root = executable.parent if platform == "windows" else executable.parent.parent
    if not python_executable(root, platform).exists():
        sys.exit(f"unexpected Python layout: {root}")
    return root


def copy_interpreter(source: Path, destination: Path) -> None:
    def ignore(directory: str, names: list[str]) -> set[str]:
        base = Path(directory).relative_to(source).as_posix()
        prefix = "" if base == "." else base + "/"
        return {name for name in names if is_excluded(prefix + name)}
    shutil.copytree(source, destination, symlinks=True, ignore=ignore)


def export_requirements(uv: Path, extras: list[str], output: Path) -> str:
    argv = [uv, "export", "--locked", "--format", "requirements-txt", "--no-emit-project", "--no-dev", "--no-header",
            "--quiet", "-o", output]
    for extra in extras:
        argv += ["--extra", extra]
    run(argv, cwd=WORKER)
    return output.read_text()


def install(uv: Path, python: Path, platform: str, requirements: Path) -> None:
    common = ["--python", python, "--link-mode", "copy"]
    run([uv, "pip", "install", *common, "--require-hashes", *index_arguments(platform), "-r", requirements])
    run([uv, "pip", "install", *common, "--no-deps", "--reinstall-package", "gc-worker", WORKER])


def make_relocatable(runtime: Path, source_root: Path, platform: str) -> None:
    stdlib = stdlib_dir(runtime, platform)
    site = stdlib / "site-packages"
    if platform == "macos":
        library = runtime / f"lib/libpython{PYTHON_VERSION}.dylib"
        run(["install_name_tool", "-id", f"@rpath/libpython{PYTHON_VERSION}.dylib", library])
        run(["codesign", "--force", "--sign", "-", "--timestamp=none", library])
    if platform != "windows":
        # uv records its install location in sysconfig.
        for config in stdlib.glob("_sysconfigdata*.py"):
            config.write_text(relocate_sysconfig(config.read_text(), str(source_root)))
        # Console scripts carry absolute shebangs; the app runs `python -m gc_worker`.
        for entry in (runtime / "bin").iterdir():
            if not entry.name.startswith("python"):
                entry.unlink()
    shutil.rmtree(runtime / "Scripts", ignore_errors=True)
    # The local worker install records the build checkout.
    for dist in site.glob("gc_worker-*.dist-info"):
        (dist / "direct_url.json").unlink(missing_ok=True)
        record = dist / "RECORD"
        record.write_text(drop_direct_url(record.read_text()))
    strip_build_paths(site, platform)
    # Headers are only for building extensions; bytecode can hold build paths.
    shutil.rmtree(site / "torch/include", ignore_errors=True)
    for cache in list(runtime.rglob("__pycache__")):
        shutil.rmtree(cache, ignore_errors=True)
    for pyc in runtime.rglob("*.pyc"):
        pyc.unlink()


def strip_build_paths(site: Path, platform: str) -> None:
    """Strips debug info from extensions uv built from sdists on this machine."""
    cache = subprocess.run([str(find_uv()), "cache", "dir"], capture_output=True, text=True, check=True).stdout.strip()
    needles = sorted({p.encode() for p in (cache, cache.replace("\\", "/"), str(ROOT))})
    changed = set(extensions_containing(site, needles))
    if not changed or platform == "windows":
        return
    for path in sorted(changed):
        if platform == "macos":
            run(["strip", "-S", path])
            # Stripping invalidates the linker's ad-hoc signature.
            run(["codesign", "--force", "--sign", "-", "--timestamp=none", path])
        else:
            run(["strip", "--strip-debug", path])
    for record in site.glob("*.dist-info/RECORD"):
        record.write_text(refresh_record(record.read_text(), site, changed))


def verify(python: Path, platform: str) -> None:
    check = "import gc_worker, torch; print('Embedded worker OK, torch', torch.__version__)"
    if platform == "macos":
        check += "; import mlx.core as mx; print('MLX device:', mx.default_device())"
    run([python, "-I", "-B", "-c", check], env={"PATH": os.environ.get("PATH", ""),
                                               **({"SYSTEMROOT": os.environ["SYSTEMROOT"]}
                                                  if "SYSTEMROOT" in os.environ else {})})


def size_of(path: Path) -> int:
    return sum(p.stat().st_size for p in path.rglob("*") if p.is_file() and not p.is_symlink())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("destination", type=Path, help="the worker directory inside the package")
    args = parser.parse_args()
    platform = current_platform()
    if platform == "macos" and os.uname().machine != "arm64":
        sys.exit("Apple Silicon (arm64) is required for MLX.")

    uv = find_uv()
    destination: Path = args.destination.resolve()
    runtime = destination / "python"
    source_root = standalone_python(uv, platform)
    shutil.rmtree(runtime, ignore_errors=True)
    destination.mkdir(parents=True, exist_ok=True)
    copy_interpreter(source_root, runtime)
    python = python_executable(runtime, platform)

    with tempfile.TemporaryDirectory() as temporary:
        requirements = Path(temporary) / "requirements.txt"
        text = export_requirements(uv, extras_for(platform), requirements)
        install(uv, python, platform, requirements)
    make_relocatable(runtime, source_root, platform)
    (destination / "runtime-id.txt").write_text(runtime_id(text, WORKER / "gc_worker") + "\n")

    if ships_gpu_install(platform):
        # "Install GPU support" (docs/WORKER_PROTOCOL.md): uv and both lock exports.
        shutil.copy2(uv, destination / uv_name(platform))
        for variant in ("torch-cuda", "torch-cpu"):
            export_requirements(uv, [variant], destination / f"{variant}.txt")

    verify(python, platform)
    print(f"Worker runtime: {size_of(destination) / 2**20:.0f} MiB in {destination}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
