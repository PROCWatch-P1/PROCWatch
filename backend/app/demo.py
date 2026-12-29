"""Two CPU hogs on one core for the priority demo; they stop by themselves."""
import os
import subprocess
import threading

from . import config
from .errors import ApiError

HOG = config.ROOT / "cpu_hog"
_running: list[subprocess.Popen] = []
_lock = threading.Lock()


def _stop(hogs: list) -> None:
    for hog in hogs:
        hog.kill()  # does nothing if it already exited
        hog.wait()  # reap it, so no zombie stays behind


def start() -> list[int]:
    with _lock:
        if any(hog.poll() is None for hog in _running):
            raise ApiError(409, "DEMO_RUNNING", "The demo load is already running")
        _stop(_running)
        core = min(os.sched_getaffinity(0))
        try:
            _running[:] = [subprocess.Popen([HOG]) for _ in range(2)]
        except OSError:
            raise ApiError(503, "DEMO_UNAVAILABLE", "cpu_hog is not built")
        for hog in _running:
            os.sched_setaffinity(hog.pid, {core})
        timer = threading.Timer(config.DEMO_SECONDS, _stop, [list(_running)])
        timer.daemon = True
        timer.start()
        return [hog.pid for hog in _running]
