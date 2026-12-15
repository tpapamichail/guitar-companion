"""Guitar Companion stem-separation worker.

Runs as an isolated child process of the macOS app and speaks the
JSON Lines protocol documented in docs/WORKER_PROTOCOL.md.
"""

__version__ = "0.1.0"
PROTOCOL_VERSION = 1
