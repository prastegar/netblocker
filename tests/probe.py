"""Synchronize DNS tests with the service's own status snapshots."""
from collections import namedtuple
import select
import subprocess
import time

Snapshot = namedtuple("Snapshot", "revision errors count blocked failed session manual detector first denied routed second seconds")

def start(build, cwd=None):
    return subprocess.Popen([build / "testd"], cwd=cwd, stdout=subprocess.PIPE, bufsize=0)

def wait(daemon, **expected):
    deadline = time.monotonic() + 5
    current = None
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([daemon.stdout], [], [], remaining)[0]:
            raise TimeoutError(f"Expected {expected}, last snapshot was {current}")
        line = daemon.stdout.readline()
        if not line:
            raise RuntimeError(f"Test daemon stopped with exit code {daemon.wait()}")
        current = Snapshot(*map(int, line.split()))
        if all(getattr(current, key) == value for key, value in expected.items()):
            return current
