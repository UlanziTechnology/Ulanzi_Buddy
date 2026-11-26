# SPDX-License-Identifier: Apache-2.0
"""One command at a time per device, across processes.

HID lets several programs open the device at once, and every program receives every reply.
A command and its reply therefore run under a small file lock in the temp directory, so replies
of two programs never mix.
"""

from __future__ import annotations

import os
import re
import tempfile
import time
from pathlib import Path
from typing import IO, Optional

LOCK_DIR = Path(tempfile.gettempdir()) / "buddy-cli"


def _key(device_id: str) -> str:
    return re.sub(r"[^A-Za-z0-9]", "_", device_id)[-64:]


class CommandLock:
    """Exclusive lock for one device; use as a context manager."""

    def __init__(self, device_id: str, timeout: float = 15.0) -> None:
        self.path = LOCK_DIR / f"{_key(device_id)}.lock"
        self.timeout = timeout
        self._file: Optional[IO[bytes]] = None

    def __enter__(self) -> "CommandLock":
        LOCK_DIR.mkdir(parents=True, exist_ok=True)
        self._file = open(self.path, "a+b")
        deadline = time.monotonic() + self.timeout
        while True:
            try:
                _lock(self._file)
                return self
            except OSError:
                if time.monotonic() >= deadline:
                    self._file.close()
                    self._file = None
                    raise TimeoutError(f"another program is using the device ({self.path.name})") from None
                time.sleep(0.02)

    def __exit__(self, *exc: object) -> None:
        if self._file is not None:
            try:
                _unlock(self._file)
            finally:
                self._file.close()
                self._file = None


if os.name == "nt":
    import msvcrt

    def _lock(f: IO[bytes]) -> None:
        f.seek(0)
        msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)

    def _unlock(f: IO[bytes]) -> None:
        f.seek(0)
        msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)

else:
    import fcntl

    def _lock(f: IO[bytes]) -> None:
        fcntl.flock(f.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)

    def _unlock(f: IO[bytes]) -> None:
        fcntl.flock(f.fileno(), fcntl.LOCK_UN)
