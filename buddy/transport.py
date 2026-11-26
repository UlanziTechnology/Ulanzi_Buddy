# SPDX-License-Identifier: Apache-2.0
"""USB transport: the Buddy text stream over HID (see docs/protocol.md).

- Open firmware: HID ``303A:4004``, product "Buddy Open". Report ``0x01`` (63 bytes, both
  directions) carries ``[len 0-62][data]``; the data of consecutive reports is one byte stream.
- Feature report ``0xD0`` (open and official firmware) reports capabilities and enters ROM
  download mode, which appears as the serial port ``303A:1001``.
"""

from __future__ import annotations

import time
from dataclasses import dataclass
from typing import Any, List, Optional

VID = 0x303A
PID_OPEN = 0x4004
PID_OFFICIAL = 0x83D7
PID_DOWNLOAD = 0x1001  # ROM download mode (USB-Serial-JTAG serial port)
PRODUCT_OPEN = "Buddy Open"
USAGE_PAGE = 0xFF00

TEXT_REPORT_ID = 0x01
TEXT_REPORT_SIZE = 63  # without the report ID
TEXT_DATA_MAX = TEXT_REPORT_SIZE - 1

CONTROL_REPORT_ID = 0xD0
MAGIC = b"BDY!"
CONTROL_VERSION = 0x01
CAP_DOWNLOAD = 0x01
CAP_TEXT_PROTOCOL = 0x02
CMD_ENTER_DOWNLOAD = 0x01


class TransportError(Exception):
    pass


@dataclass(frozen=True)
class DeviceInfo:
    """One USB device: ``id`` is the serial number (chip MAC) or, if empty, the HID path."""

    id: str
    path: bytes
    kind: str  # "open" / "official"
    description: str


def hid_module() -> Optional[Any]:
    try:
        import hid  # type: ignore[import-not-found]
    except ImportError:
        return None
    return hid if hasattr(hid, "device") and hasattr(hid, "enumerate") else None


def _require_hid() -> Any:
    hid = hid_module()
    if hid is None:
        raise TransportError("hidapi is not installed: run `pip install -e .` in the repository folder")
    return hid


def _entries(pid: int) -> List[dict]:
    hid = hid_module()
    if hid is None:
        return []
    items = hid.enumerate(VID, pid)
    # Windows lists one entry per top-level collection; other systems may report usage page 0.
    tagged = [i for i in items if i.get("usage_page") == USAGE_PAGE]
    return tagged or items


def _info(entry: dict, kind: str) -> DeviceInfo:
    path = entry["path"]
    ident = entry.get("serial_number") or path.decode("utf-8", "replace")
    product = entry.get("product_string") or ""
    return DeviceInfo(ident, path, kind, product)


def find_open() -> List[DeviceInfo]:
    """Devices running the open firmware."""
    return [_info(e, "open") for e in _entries(PID_OPEN) if (e.get("product_string") or "") == PRODUCT_OPEN]


def find_official() -> List[DeviceInfo]:
    """Devices running the official firmware."""
    return [_info(e, "official") for e in _entries(PID_OFFICIAL)]


def find_download_ports() -> List[str]:
    """Serial ports of chips waiting in ROM download mode."""
    from serial.tools import list_ports

    return [p.device for p in list_ports.comports() if p.vid == VID and p.pid == PID_DOWNLOAD]


def _open_path(path: bytes) -> Any:
    hid = _require_hid()
    handle = hid.device()
    handle.open_path(path)
    return handle


class HidPort:
    """Serial-like byte stream over report 0x01 (``write`` / ``read`` / ``reset_input_buffer``)."""

    def __init__(self, device: DeviceInfo, read_timeout: float = 0.05) -> None:
        self.device = device
        self._handle = _open_path(device.path)
        self._timeout_ms = max(1, int(read_timeout * 1000))
        self._buffer = bytearray()

    def write(self, data: bytes) -> int:
        for start in range(0, len(data), TEXT_DATA_MAX):
            chunk = data[start:start + TEXT_DATA_MAX]
            report = bytes([TEXT_REPORT_ID, len(chunk)]) + chunk
            report += bytes(1 + TEXT_REPORT_SIZE - len(report))
            if self._handle.write(report) < 0:
                raise OSError("HID write failed")
        return len(data)

    def flush(self) -> None:
        pass

    def _read_report(self, timeout_ms: int) -> bool:
        # hidapi treats timeout 0 as "block forever"; 1 ms is the shortest poll.
        report = self._handle.read(1 + TEXT_REPORT_SIZE, max(1, timeout_ms))
        if not report:
            return False
        report = bytes(report)
        if report[0] == TEXT_REPORT_ID and len(report) >= 2:
            self._buffer.extend(report[2:2 + min(report[1], TEXT_DATA_MAX)])
        return True

    def read(self, size: int) -> bytes:
        if not self._buffer:
            self._read_report(self._timeout_ms)
        while self._buffer and len(self._buffer) < size and self._read_report(0):
            pass
        chunk = bytes(self._buffer[:size])
        del self._buffer[:size]
        return chunk

    def reset_input_buffer(self) -> None:
        self._buffer.clear()
        while self._read_report(0):
            pass
        self._buffer.clear()

    def close(self) -> None:
        try:
            self._handle.close()
        except Exception:  # noqa: BLE001 - the device may already be gone
            pass


def open_device(ident: str) -> HidPort:
    """Open the open-firmware device with this id (serial number or path)."""
    for dev in find_open():
        if ident in (dev.id, dev.path.decode("utf-8", "replace")):
            return HidPort(dev)
    raise TransportError(f"no Buddy with id {ident}")


def read_capabilities(device: DeviceInfo) -> Optional[int]:
    """Capabilities from feature report 0xD0, or None if the firmware does not support it."""
    try:
        handle = _open_path(device.path)
    except Exception:  # noqa: BLE001 - busy or gone
        return None
    try:
        data = bytes(handle.get_feature_report(CONTROL_REPORT_ID, 8))
    except Exception:  # noqa: BLE001 - older firmware has no such report
        return None
    finally:
        handle.close()
    # Some hidapi backends drop the report ID from the returned buffer.
    if data[:1] == bytes([CONTROL_REPORT_ID]):
        data = data[1:]
    if len(data) >= 6 and data[:4] == MAGIC and data[4] == CONTROL_VERSION:
        return data[5]
    return None


def enter_download(device: DeviceInfo, wait_s: float = 8.0) -> Optional[str]:
    """Ask the device to restart into ROM download mode; returns the serial port, or None."""
    before = set(find_download_ports())
    handle = _open_path(device.path)
    try:
        handle.send_feature_report(bytes([CONTROL_REPORT_ID, *MAGIC, CONTROL_VERSION, CMD_ENTER_DOWNLOAD, 0]))
    finally:
        try:
            handle.close()
        except Exception:  # noqa: BLE001 - the device may already be gone
            pass
    deadline = time.monotonic() + wait_s
    while time.monotonic() < deadline:
        time.sleep(0.2)
        new = [p for p in find_download_ports() if p not in before]
        if new:
            time.sleep(0.5)  # let the OS finish setting up the port
            return new[0]
    return None
