#!/usr/bin/env python3
"""Integration tests for libufid.so Python binding and tools/usbmon_cdb.py."""

from __future__ import annotations

import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bindings" / "python"))
sys.path.insert(0, str(ROOT / "tools"))

import ufid
import usbmon_cdb


def test_python_libufid_binding() -> None:
    assert ufid._LIB is not None, "Expected libufid.so to be loaded via ctypes"
    ver = ufid.version()
    assert ver == "0.3.0", f"Unexpected version: {ver}"

    # Test external DB decoding via libufid.so
    res = ufid.decode_nand_id("9bc5587130", nand_db=str(ROOT / "data" / "nand_db.tsv"))
    assert res["tool"] == "usb-flash-id"
    nand = res["nand"]
    assert nand["valid"] is True
    assert nand["source"] == "external-db"
    assert "YMTC" in nand["manufacturer"]
    assert "YMN09TC1B1HC6C" in nand["part_guess"]

    # Test live device scan via libufid.so
    scan = ufid.scan_devices(raw_hex=False)
    assert scan["tool"] == "usb-flash-id"
    assert isinstance(scan["devices"], list)


def test_usbmon_cbw_csw_parser() -> None:
    sample_capture = [
        # 1. Standard SCSI INQUIRY (0x12) CBW + CSW Passed
        "ffff888100001000 100001 S Bo:1:004:2 -115 31 = "
        "55534243 01000000 24000000 80000612 00000024 00000000 00000000 000000",
        "ffff888100001000 100002 C Bi:1:004:1 0 13 = "
        "55534253 01000000 00000000 00",
        # 2. Phison vendor Read Flash ID (06 56 ...) CBW + CSW Passed
        "ffff888100001000 100010 S Bo:1:004:2 -115 31 = "
        "55534243 02000000 00020000 80000c06 56000000 00000000 00000000 000000",
        "ffff888100001000 100011 C Bi:1:004:1 0 13 = "
        "55534253 02000000 00000000 00",
        # 3. SMI vendor Read Flash ID (F0 06 ...) CBW + CSW Failed
        "ffff888100001000 100020 S Bo:1:003:2 -115 31 = "
        "55534243 03000000 12020000 80000cf0 06000000 00000000 00000001 000000",
        "ffff888100001000 100021 C Bi:1:003:1 0 13 = "
        "55534253 03000000 12020000 01",
    ]

    all_recs = usbmon_cdb.parse_usbmon_lines(sample_capture, vendor_only=False)
    assert len(all_recs) == 3
    assert all_recs[0]["scsi_name"] == "INQUIRY"
    assert all_recs[0]["is_vendor"] is False
    assert all_recs[0]["csw_status"] == "Passed"

    vendor_recs = usbmon_cdb.parse_usbmon_lines(sample_capture, vendor_only=True)
    assert len(vendor_recs) == 2
    assert vendor_recs[0]["opcode"] == "0x06"
    assert vendor_recs[0]["cdb_hex"].startswith("06 56")
    assert vendor_recs[0]["transfer_len"] == 512
    assert vendor_recs[0]["csw_status"] == "Passed"

    assert vendor_recs[1]["opcode"] == "0xf0"
    assert vendor_recs[1]["cdb_hex"].startswith("F0 06")
    assert vendor_recs[1]["transfer_len"] == 530
    assert vendor_recs[1]["csw_status"] == "Failed"
    assert vendor_recs[1]["csw_residue"] == 530


if __name__ == "__main__":
    os.chdir(ROOT)
    test_python_libufid_binding()
    test_usbmon_cbw_csw_parser()
    print("All Python libufid.so & usbmon_cdb.py tests passed!")
