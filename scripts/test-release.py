#!/usr/bin/env python3
"""Check a relocated release or a Homebrew installation without downloading models."""
import json
import plistlib
import subprocess
import sys
import tempfile
from pathlib import Path

app = Path(sys.argv[1]).resolve()
contents = app / "Contents"
info = plistlib.loads((contents / "Info.plist").read_bytes())
assert "GCWorkerPython" not in info, "Development build points at an external worker"
runtime = contents / "Resources/worker/python"
python = runtime / "bin/python3"
assert python.resolve().is_relative_to(runtime) and python.is_file()
for link in runtime.rglob("*"):
    if link.is_symlink():
        assert link.resolve().is_relative_to(runtime), f"External symlink: {link}"
for binary in (contents / "MacOS" / info["CFBundleExecutable"], runtime / "lib/libpython3.12.dylib",
               *runtime.glob("lib/python3.12/_sysconfigdata*.py")):
    assert str(Path.home()).encode() not in binary.read_bytes(), f"Local home path: {binary}"
site = runtime / "lib/python3.12/site-packages"
for metadata in site.glob("*.dist-info/direct_url.json"):
    assert not json.loads(metadata.read_text())["url"].startswith("file:"), metadata
assert not list(runtime.rglob("*.pyc")), "Bytecode can contain absolute build paths"

with tempfile.TemporaryDirectory() as home:
    reply = subprocess.run(
        [python, "-I", "-B", "-m", "gc_worker", "--model-dir", str(Path(home) / "Models")],
        env={"HOME": home, "PATH": "/opt/homebrew/bin:/usr/bin:/bin", "HF_HUB_DISABLE_TELEMETRY": "1"},
        input='{"type":"hello","id":"h"}\n{"type":"list_models","id":"l"}\n',
        text=True, stdout=subprocess.PIPE, check=True, timeout=90,
    )
    hello, catalog = map(json.loads, reply.stdout.splitlines())
    assert hello["protocol"] == 1 and hello["mlx_device"] != "unavailable", hello
    assert {m["mode"] for m in catalog["models"] if m["available"]} >= {"band4", "band6", "vocals"}
    print(hello)

subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
print("Verified self-contained app", info["CFBundleShortVersionString"])
