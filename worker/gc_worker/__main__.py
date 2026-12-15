"""Entry point: ``python -I -m gc_worker --model-dir DIR``.

stdout carries protocol events only. Anything the ML stack prints is
redirected to stderr so it can never corrupt the JSON Lines stream.
"""

from __future__ import annotations

import argparse
import os
import sys

from .engine import SeparationEngine
from .mlx_backend import MLXBackend, mlx_device_name
from .server import Server


def main() -> int:
    parser = argparse.ArgumentParser(prog="gc_worker")
    parser.add_argument("--model-dir", required=True)
    args = parser.parse_args()

    protocol_out = os.fdopen(os.dup(sys.stdout.fileno()), "w", buffering=1, encoding="utf-8")
    os.dup2(sys.stderr.fileno(), sys.stdout.fileno())
    sys.stdout = sys.stderr

    try:
        import mlx_audio_separator  # noqa: F401
        from importlib.metadata import version
        info = {"mlx_device": mlx_device_name(),
                "separator_version": version("mlx-audio-separator")}
    except Exception as exc:  # report instead of crashing; app shows diagnostics
        info = {"mlx_device": "unavailable", "startup_error": repr(exc)}

    engine = SeparationEngine(args.model_dir, MLXBackend(args.model_dir))
    server = Server(engine, model_dir=args.model_dir, out=protocol_out, info=info)
    for line in sys.stdin:
        if not server.handle_line(line):
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
