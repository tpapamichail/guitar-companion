"""Entry point: ``python -I -m gc_worker --model-dir DIR [--backend B] [--device D]``.

stdout carries protocol events only. Anything the ML stack prints is
redirected to stderr so it can never corrupt the JSON Lines stream.
No ML library is imported here: ``backends.select`` probes them lazily.
"""

from __future__ import annotations

import argparse
import os
import sys

from .backends import BACKENDS, DEVICES, select
from .engine import SeparationEngine
from .server import Server


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="gc_worker")
    parser.add_argument("--model-dir", required=True)
    parser.add_argument("--backend", choices=("auto",) + BACKENDS, default="auto")
    parser.add_argument("--device", choices=DEVICES, default="auto")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)

    protocol_out = os.fdopen(os.dup(sys.stdout.fileno()), "w", buffering=1, encoding="utf-8")
    os.dup2(sys.stderr.fileno(), sys.stdout.fileno())
    sys.stdout = sys.stderr

    # Never raises for a missing library: the status carries the reason
    # (``startup_error`` in hello) and the app shows diagnostics.
    status, backend = select(args.backend, args.device, args.model_dir)
    engine = SeparationEngine(args.model_dir, backend)
    server = Server(engine, model_dir=args.model_dir, out=protocol_out, status=status)
    for line in sys.stdin:
        if not server.handle_line(line):
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
