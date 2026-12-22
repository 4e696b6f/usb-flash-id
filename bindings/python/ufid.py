"""Zero-dependency Python binding for usb-flash-id (uses libufid.so via ctypes with CLI fallback)."""

from __future__ import annotations

import ctypes
import json
import os
import subprocess
from pathlib import Path
from typing import Any, Optional

_REPO_ROOT = Path(__file__).resolve().parents[2]


def _load_library() -> Optional[ctypes.CDLL]:
    candidates = [
        os.environ.get("UFID_LIB_PATH"),
        str(_REPO_ROOT / "libufid.so"),
        "/usr/local/lib/libufid.so",
        "/usr/lib/libufid.so",
        "libufid.so",
    ]
    for cand in candidates:
        if not cand:
            continue
        try:
            lib = ctypes.CDLL(cand)
        except OSError:
            continue

        lib.ufid_api_version.argtypes = []
        lib.ufid_api_version.restype = ctypes.c_char_p

        lib.ufid_scan_json.argtypes = [
            ctypes.c_char_p,
            ctypes.c_char_p,
            ctypes.c_bool,
            ctypes.c_char_p,
            ctypes.c_bool,
        ]
        lib.ufid_scan_json.restype = ctypes.c_void_p

        lib.ufid_decode_nand_json.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
        lib.ufid_decode_nand_json.restype = ctypes.c_void_p

        lib.ufid_free_string.argtypes = [ctypes.c_void_p]
        lib.ufid_free_string.restype = None
        return lib
    return None


_LIB = _load_library()


def _consume_c_json(lib: ctypes.CDLL, ptr: int) -> dict[str, Any]:
    if not ptr:
        raise RuntimeError("libufid returned NULL")
    try:
        raw = ctypes.cast(ptr, ctypes.c_char_p).value
        if raw is None:
            raise RuntimeError("libufid returned empty string")
        return json.loads(raw.decode("utf-8"))
    finally:
        lib.ufid_free_string(ptr)


def version() -> str:
    if _LIB is not None:
        return _LIB.ufid_api_version().decode("utf-8")
    bin_path = str(_REPO_ROOT / "usb-flash-id")
    out = subprocess.check_output([bin_path, "--version"], text=True).strip()
    return out


def scan_devices(
    device: Optional[str] = None,
    nand_db: Optional[str] = None,
    probe_vendor: bool = False,
    force_driver: Optional[str] = None,
    raw_hex: bool = False,
) -> dict[str, Any]:
    """Scan connected USB flash devices and return parsed diagnostic dict."""
    if _LIB is not None:
        ptr = _LIB.ufid_scan_json(
            device.encode("utf-8") if device else None,
            nand_db.encode("utf-8") if nand_db else None,
            bool(probe_vendor),
            force_driver.encode("utf-8") if force_driver else None,
            bool(raw_hex),
        )
        return _consume_c_json(_LIB, ptr)

    cmd = [str(_REPO_ROOT / "usb-flash-id"), "--json"]
    if device:
        cmd.extend(["--device", device])
    if nand_db:
        cmd.extend(["--nand-db", nand_db])
    if probe_vendor:
        cmd.append("--probe-vendor")
    if force_driver:
        cmd.extend(["--force-driver", force_driver])
    if raw_hex:
        cmd.append("--raw")
    return json.loads(subprocess.check_output(cmd, text=True))


def decode_nand_id(hex_id: str, nand_db: Optional[str] = None) -> dict[str, Any]:
    """Decode a raw hex NAND Flash ID string into a structured dict."""
    if _LIB is not None:
        ptr = _LIB.ufid_decode_nand_json(
            hex_id.encode("utf-8"),
            nand_db.encode("utf-8") if nand_db else None,
        )
        return _consume_c_json(_LIB, ptr)

    cmd = [str(_REPO_ROOT / "usb-flash-id"), "--json", "--decode-id", hex_id]
    if nand_db:
        cmd.extend(["--nand-db", nand_db])
    return json.loads(subprocess.check_output(cmd, text=True))


if __name__ == "__main__":
    print(json.dumps(scan_devices(), indent=2))
