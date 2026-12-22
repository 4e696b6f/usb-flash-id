#!/usr/bin/env python3
"""
usbmon_cdb.py — Linux usbmon USB Mass Storage CBW/CDB & CSW Protocol Inspector

Parses Linux usbmon text streams (e.g. `sudo cat /sys/kernel/debug/usb/usbmon/1u`)
or saved capture files and extracts USB Mass Storage Bulk-Only Transport (BOT):
  - CBW ('USBC' / 55 53 42 43): SCSI CDB bytes, direction, length, vendor opcode flag
  - CSW ('USBS' / 55 53 42 53): Command status (Passed / Failed / Phase Error)

Ideal for safely inspecting read-only vendor SCSI CDBs captured from a VM or tool.
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from typing import Any, Iterable, Optional

STANDARD_SCSI_OPCODES: dict[int, str] = {
    0x00: "TEST UNIT READY",
    0x01: "REZERO UNIT",
    0x03: "REQUEST SENSE",
    0x04: "FORMAT UNIT",
    0x12: "INQUIRY",
    0x15: "MODE SELECT(6)",
    0x1A: "MODE SENSE(6)",
    0x1B: "START STOP UNIT",
    0x1C: "RECEIVE DIAGNOSTIC",
    0x1D: "SEND DIAGNOSTIC",
    0x1E: "PREVENT ALLOW MEDIUM REMOVAL",
    0x23: "READ FORMAT CAPACITIES",
    0x25: "READ CAPACITY(10)",
    0x28: "READ(10)",
    0x2A: "WRITE(10)",
    0x2F: "VERIFY(10)",
    0x35: "SYNCHRONIZE CACHE(10)",
    0x3B: "WRITE BUFFER",
    0x3C: "READ BUFFER",
    0x42: "UNMAP",
    0x4A: "GET EVENT STATUS NOTIFICATION",
    0x55: "MODE SELECT(10)",
    0x5A: "MODE SENSE(10)",
    0x85: "ATA PASS-THROUGH(16)",
    0x88: "READ(16)",
    0x8A: "WRITE(16)",
    0x9E: "SERVICE ACTION IN(16)",
    0xA0: "REPORT LUNS",
    0xA1: "ATA PASS-THROUGH(12)",
    0xA8: "READ(12)",
    0xAA: "WRITE(12)",
}

CSW_STATUS_NAMES: dict[int, str] = {
    0x00: "Passed",
    0x01: "Failed",
    0x02: "Phase Error",
}

_DATA_RE = re.compile(r"=\s*([0-9a-fA-F ]+)\s*$")


def is_vendor_opcode(opcode: int) -> bool:
    if opcode in STANDARD_SCSI_OPCODES:
        return False
    # Standard vendor-specific ranges + commonly used Phison 0x06 / SMI 0xF0 / Alcor 0x81-0x82
    return opcode == 0x06 or opcode >= 0xC0 or opcode not in STANDARD_SCSI_OPCODES


def extract_usbmon_payload(line: str) -> Optional[tuple[str, str, str, bytes]]:
    """
    Extract (timestamp, event_type, pipe_addr, payload_bytes) from a usbmon 'u' text line.
    Example usbmon line:
      ffff8881... 123456789 S Bo:1:004:2 -115 31 = 55534243 01000000 00020000 80000c06 56000000 00000000 00000000 000000
    """
    m = _DATA_RE.search(line)
    if not m:
        return None
    parts = line[: m.start()].split()
    if len(parts) < 4:
        return None
    timestamp = parts[1]
    event = parts[2]
    pipe = parts[3]
    hex_clean = re.sub(r"\s+", "", m.group(1))
    if len(hex_clean) < 8 or (len(hex_clean) % 2) != 0:
        return None
    try:
        payload = bytes.fromhex(hex_clean)
    except ValueError:
        return None
    return timestamp, event, pipe, payload


def parse_usbmon_lines(lines: Iterable[str], vendor_only: bool = False) -> list[dict[str, Any]]:
    records: list[dict[str, Any]] = []
    pending_by_tag: dict[int, dict[str, Any]] = {}

    for line in lines:
        parsed = extract_usbmon_payload(line)
        if not parsed:
            continue
        ts, event, pipe, payload = parsed

        # USB Mass Storage CBW: signature 'USBC' (0x43425355 LE), 31 bytes
        if len(payload) >= 31 and payload[:4] == b"USBC":
            sig, tag, xfer_len, flags, lun, cdb_len = struct.unpack("<4sIIBBB", payload[:15])
            _ = sig
            cdb_len = min(cdb_len, 16)
            cdb = payload[15 : 15 + cdb_len]
            if not cdb:
                continue
            opcode = cdb[0]
            vendor = is_vendor_opcode(opcode)
            rec: dict[str, Any] = {
                "timestamp": ts,
                "pipe": pipe,
                "tag": f"0x{tag:08x}",
                "direction": "IN" if (flags & 0x80) else ("OUT" if xfer_len > 0 else "NONE"),
                "transfer_len": xfer_len,
                "lun": lun & 0x0F,
                "opcode": f"0x{opcode:02x}",
                "scsi_name": STANDARD_SCSI_OPCODES.get(opcode, "VENDOR_SPECIFIC"),
                "is_vendor": vendor,
                "cdb_hex": " ".join(f"{b:02X}" for b in cdb),
                "csw_status": None,
                "csw_residue": None,
            }
            pending_by_tag[tag] = rec
            if not vendor_only or vendor:
                records.append(rec)

        # USB Mass Storage CSW: signature 'USBS', 13 bytes
        elif len(payload) >= 13 and payload[:4] == b"USBS" and event == "C":
            _, tag, residue, status = struct.unpack("<4sIIB", payload[:13])
            if tag in pending_by_tag:
                pending_by_tag[tag]["csw_status"] = CSW_STATUS_NAMES.get(status, f"0x{status:02x}")
                pending_by_tag[tag]["csw_residue"] = residue

    return records


def main(argv: Optional[list[str]] = None) -> int:
    ap = argparse.ArgumentParser(
        description="Decode USB Mass Storage CBW/CDB & CSW packets from Linux usbmon captures."
    )
    ap.add_argument(
        "file",
        nargs="?",
        default="-",
        help="Path to usbmon text capture (or '-' for stdin, e.g. sudo cat /sys/kernel/debug/usb/usbmon/1u)",
    )
    ap.add_argument(
        "--vendor-only",
        action="store_true",
        help="Only display non-standard / vendor-specific SCSI CDBs",
    )
    ap.add_argument("--json", action="store_true", help="Output JSON")
    args = ap.parse_args(argv)

    if args.file == "-":
        lines = sys.stdin
        records = parse_usbmon_lines(lines, vendor_only=args.vendor_only)
    else:
        with open(args.file, "r", encoding="utf-8", errors="replace") as fh:
            records = parse_usbmon_lines(fh, vendor_only=args.vendor_only)

    if args.json:
        print(json.dumps({"cbw_commands": records}, indent=2))
        return 0

    if not records:
        print("No USB Mass Storage CBW packets found.")
        return 0

    for r in records:
        tag_mark = "[VENDOR]" if r["is_vendor"] else "[STD]   "
        status = r["csw_status"] or "pending"
        print(
            f"{tag_mark} ts={r['timestamp']} {r['pipe']} dir={r['direction']:<4} "
            f"len={r['transfer_len']:<5} {r['scsi_name']:<20} CDB: {r['cdb_hex']}  (CSW: {status})"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
