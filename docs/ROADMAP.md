# Roadmap — `usb-flash-id`

## v0.1.0 (Completed): Core Foundation & Diagnostics CLI
- [x] Standalone zero-dependency C11 project (`gcc` + `make`)
- [x] Linux `sysfs` discovery for USB mass-storage devices (including `0 B` / Mask-ROM drives without partitions)
- [x] Strictly read-only `SG_IO` layer (`INQUIRY`, `TEST UNIT READY`, `READ CAPACITY(10)`, Fixed & Descriptor Sense decoding)
- [x] Controller identification (VID/PID + SCSI signatures) and health / ROM-mode diagnostics
- [x] NAND Flash ID decoder (`--decode-id`) with JEDEC/ONFI manufacturer table and starter database
- [x] Human-readable, `--raw`, and RFC 8259 `--json` output + unit tests

## v0.2.0 (Completed): Read-Only Controller Drivers & External NAND DB
- [x] **Phison driver (`src/drivers/phison.c`):** Read-only `06 05` vendor info block & `06 56` NAND Flash ID for `PS2251-xx` / `PS23xx`
- [x] **Silicon Motion driver (`src/drivers/smi.c`):** Read-only `F0 06` / `F0 20` Flash-ID query for `SM325x` / `SM326x` / `SM328x` (including silent `00`/`FF` NAND bus detection)
- [x] `--probe-vendor`, `--force-driver <name>`, and `--list-drivers` CLI options
- [x] External database loader (`src/nand_db.c`) supporting both TSV (`data/nand_db.tsv`) and `iTXTech/fdfdb` JSON (`--nand-db`)
- [x] Expanded unit tests for TSV/`fdfdb` parsers and Phison/SMI binary parsers

## v0.3.0 (Completed): Shared Library, Python Binding, Forensics & Packaging
- [x] Shared library (`libufid.so`) with ABI-stable C API ([include/ufid_api.h](include/ufid_api.h)) and strict symbol visibility
- [x] Zero-dependency Python `ctypes` binding ([bindings/python/ufid.py](bindings/python/ufid.py)) with CLI fallback
- [x] Linux `usbmon` CBW/CDB & CSW protocol inspector ([tools/usbmon_cdb.py](tools/usbmon_cdb.py)) for safely verifying new controller CDBs
- [x] Manpage ([man/usb-flash-id.1](man/usb-flash-id.1)), `make install` (`PREFIX`/`DESTDIR`), system-wide DB lookup, Arch `packaging/PKGBUILD`, and GitHub Actions CI (`make test` + `make asan`)

## v0.4.0+ (Planned): Additional Verified Controllers
- [ ] Additional read-only controller drivers (e.g. Alcor Micro `AU698x`, Chipsbank `CBM209x`, FirstChip) once verified via `usbmon` captures on physical test drives
- [ ] Multi-CE / multi-channel NAND Flash ID reporting when multiple dies are populated
