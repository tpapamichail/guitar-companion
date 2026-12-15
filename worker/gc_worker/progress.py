"""Progress reporting and cooperative cancellation.

The separation library drives its inference loops with ``tqdm``. We replace
that name in the library's modules with a minimal tqdm-compatible class that
reports progress to the protocol and raises ``JobCancelled`` between chunks.
"""

from __future__ import annotations

import threading
from typing import Callable, Iterable

ProgressCallback = Callable[[int, int], None]


class JobCancelled(Exception):
    """Raised inside the inference loop when the job was cancelled."""


class CancelToken:
    def __init__(self) -> None:
        self._event = threading.Event()

    def cancel(self) -> None:
        self._event.set()

    @property
    def cancelled(self) -> bool:
        return self._event.is_set()

    def check(self) -> None:
        if self.cancelled:
            raise JobCancelled()


def make_progress_class(on_progress: ProgressCallback, token: CancelToken) -> type:
    class ReportingProgress:
        def __init__(self, iterable: Iterable | None = None, total: int | None = None, **_kwargs):
            self.iterable = iterable
            if total is None and iterable is not None and hasattr(iterable, "__len__"):
                total = len(iterable)  # type: ignore[arg-type]
            self.total = total or 0
            self.n = 0

        def __iter__(self):
            for item in self.iterable or ():
                token.check()
                yield item
                self.update(1)

        def update(self, n: int = 1) -> None:
            token.check()  # download loops only call update()
            self.n += n
            on_progress(self.n, self.total)

        def close(self) -> None:
            pass

        def set_description(self, *_args, **_kwargs) -> None:
            pass

        def __enter__(self):
            return self

        def __exit__(self, *_exc) -> None:
            self.close()

    return ReportingProgress
