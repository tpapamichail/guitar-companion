import pytest

from gc_worker.progress import CancelToken, JobCancelled, make_progress_class


def test_progress_class_iterates_and_reports_fraction():
    seen = []
    cls = make_progress_class(lambda done, total: seen.append((done, total)), CancelToken())
    assert list(cls(range(4), desc="x")) == [0, 1, 2, 3]
    assert seen[-1] == (4, 4)
    assert seen[0] == (1, 4)


def test_progress_class_uses_explicit_total():
    seen = []
    cls = make_progress_class(lambda d, t: seen.append((d, t)), CancelToken())
    list(cls(iter([1, 2]), total=2))
    assert seen == [(1, 2), (2, 2)]


def test_progress_class_raises_when_cancelled():
    token = CancelToken()
    cls = make_progress_class(lambda d, t: None, token)
    it = iter(cls(range(10)))
    next(it)
    token.cancel()
    with pytest.raises(JobCancelled):
        next(it)


def test_progress_class_supports_manual_update_api():
    seen = []
    cls = make_progress_class(lambda d, t: seen.append((d, t)), CancelToken())
    bar = cls(total=8)
    bar.update(4)
    bar.close()
    assert seen == [(4, 8)]
